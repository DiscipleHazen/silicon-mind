#include "graph/complexity_graph.hpp"
#include "graph/content_loader.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <sstream>
#include <unordered_set>
#include <utility>

namespace silicon_mind::graph {

namespace {

double sanitize_unit(double value) {
    if (!std::isfinite(value)) {
        return 0.0;
    }
    return std::clamp(value, 0.0, 1.0);
}

double compute_collection_illumination(double average_mastery, double mastered_ratio) {
    return std::clamp(0.75 * average_mastery + 0.25 * mastered_ratio, 0.0, 1.0);
}

EdgeStatus compute_edge_status(double from_mastery, double to_mastery) {
    if (from_mastery <= 0.0 && to_mastery <= 0.0) {
        return EdgeStatus::Dim;
    }
    if (from_mastery >= kPrereqMasteryThreshold && to_mastery >= kPrereqMasteryThreshold) {
        return EdgeStatus::Illuminated;
    }
    return EdgeStatus::Partial;
}

double compute_edge_illumination(EdgeKind kind, double from_glow, double to_glow) {
    if (kind == EdgeKind::Prerequisite) {
        return std::clamp(0.60 * from_glow + 0.40 * to_glow, 0.0, 1.0);
    }
    return std::clamp(0.50 * from_glow + 0.50 * to_glow, 0.0, 1.0);
}

std::string make_edge_key(std::string_view from, std::string_view to, EdgeKind kind) {
    std::string key;
    key.reserve(from.size() + to.size() + 16);
    key.append(from);
    key.push_back('|');
    key.append(to);
    key.push_back('|');
    key.append(to_string(kind));
    return key;
}

// Strict weak ordering for due-review urgency:
// 1. Reviewed cards with a measured retrievability rank ahead of unreviewed cards (std::nullopt).
// 2. Among cards with measured retrievability, lower retrievability ranks first.
// 3. Earlier next_due_at_ms ranks first (present before absent).
// 4. Higher due_card_count ranks first.
// 5. Ready full-content nodes before planned nodes.
// 6. Lower tier, then topological rank, then lexicographical node_id.
bool due_recommendation_less(
    const NodeRecommendation& a,
    std::size_t a_topo_rank,
    const NodeRecommendation& b,
    std::size_t b_topo_rank) {
    if (a.min_retrievability.has_value() != b.min_retrievability.has_value()) {
        return a.min_retrievability.has_value();
    }
    if (a.min_retrievability.has_value() && b.min_retrievability.has_value()) {
        if (*a.min_retrievability != *b.min_retrievability) {
            return *a.min_retrievability < *b.min_retrievability;
        }
    }
    if (a.next_due_at_ms.has_value() != b.next_due_at_ms.has_value()) {
        return a.next_due_at_ms.has_value();
    }
    if (a.next_due_at_ms.has_value() && b.next_due_at_ms.has_value()) {
        if (*a.next_due_at_ms != *b.next_due_at_ms) {
            return *a.next_due_at_ms < *b.next_due_at_ms;
        }
    }
    if (a.due_card_count != b.due_card_count) {
        return a.due_card_count > b.due_card_count;
    }
    if (a.has_full_content != b.has_full_content) {
        return a.has_full_content;
    }
    if (a.tier != b.tier) {
        return a.tier < b.tier;
    }
    if (a_topo_rank != b_topo_rank) {
        return a_topo_rank < b_topo_rank;
    }
    return a.node_id < b.node_id;
}

int reason_bucket(RecommendationReason reason) noexcept {
    switch (reason) {
        case RecommendationReason::DueReview:
            return 0;
        case RecommendationReason::ContinueProgress:
            return 1;
        case RecommendationReason::ReadyFrontier:
            return 2;
        case RecommendationReason::ExploreWithPrimer:
            return 3;
    }
    return 4;
}

double compute_priority_score(const NodeRecommendation& rec) {
    switch (rec.reason) {
        case RecommendationReason::DueReview: {
            const double urgency = rec.min_retrievability.has_value()
                ? (1.0 - sanitize_unit(*rec.min_retrievability))
                : 0.05;
            return 100.0 + 50.0 * urgency + std::min(static_cast<double>(rec.due_card_count), 10.0);
        }
        case RecommendationReason::ContinueProgress:
            return 60.0 + 30.0 * sanitize_unit(rec.mastery) + (rec.has_full_content ? 5.0 : 0.0);
        case RecommendationReason::ReadyFrontier:
            return 40.0 - static_cast<double>(rec.tier) + (rec.has_full_content ? 5.0 : 0.0);
        case RecommendationReason::ExploreWithPrimer:
            return 20.0 - static_cast<double>(rec.missing_prereq_count) -
                   0.5 * static_cast<double>(rec.tier) + (rec.has_full_content ? 5.0 : 0.0);
    }
    return 0.0;
}

} // namespace

ComplexityGraph::ComplexityGraph(GraphCatalog catalog)
    : catalog_(std::move(catalog)) {
    validate_and_index();
    verify_acyclic_and_sort();
}

ComplexityGraph ComplexityGraph::from_catalog(GraphCatalog catalog) {
    return ComplexityGraph(std::move(catalog));
}

ComplexityGraph ComplexityGraph::load_from_directory(const std::filesystem::path& content_dir) {
    return ComplexityGraph(ContentLoader::load_from_directory(content_dir));
}

void ComplexityGraph::validate_and_index() {
    if (catalog_.access_mode.empty()) {
        catalog_.access_mode = std::string(kOpenNonlinearAccessMode);
    } else if (catalog_.access_mode != kOpenNonlinearAccessMode) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            "ComplexityGraph requires access_mode \"open_nonlinear\"");
    }

    tier_index_by_num_.clear();
    for (std::size_t i = 0; i < catalog_.tiers.size(); ++i) {
        const int tier = catalog_.tiers[i].tier;
        if (tier < kMinTier || tier > kMaxTier) {
            throw GraphError(GraphErrorCode::SchemaError, "Tier out of range [0, 5]");
        }
        if (!tier_index_by_num_.emplace(tier, i).second) {
            throw GraphError(
                GraphErrorCode::DuplicateEntry,
                "Duplicate tier in catalog: " + std::to_string(tier));
        }
    }

    subject_index_by_id_.clear();
    for (std::size_t i = 0; i < catalog_.subjects.size(); ++i) {
        const auto& subj = catalog_.subjects[i];
        if (tier_index_by_num_.find(subj.tier) == tier_index_by_num_.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                "Subject '" + subj.id + "' references unknown tier " + std::to_string(subj.tier));
        }
        if (!subject_index_by_id_.emplace(subj.id, i).second) {
            throw GraphError(
                GraphErrorCode::DuplicateEntry,
                "Duplicate subject in catalog: '" + subj.id + "'");
        }
    }

    node_index_by_id_.clear();
    for (std::size_t i = 0; i < catalog_.nodes.size(); ++i) {
        const auto& node = catalog_.nodes[i];
        if (node.id.empty()) {
            throw GraphError(GraphErrorCode::SchemaError, "Node id must not be empty");
        }
        const auto subj_it = subject_index_by_id_.find(node.subject);
        if (subj_it == subject_index_by_id_.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                "Node '" + node.id + "' references unknown subject '" + node.subject + "'");
        }
        if (tier_index_by_num_.find(node.tier) == tier_index_by_num_.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                "Node '" + node.id + "' references unknown tier " + std::to_string(node.tier));
        }
        if (catalog_.subjects[subj_it->second].tier != node.tier) {
            throw GraphError(
                GraphErrorCode::ContentMismatch,
                "Node '" + node.id + "' tier does not match subject '" + node.subject + "'");
        }
        if (!node_index_by_id_.emplace(node.id, i).second) {
            throw GraphError(
                GraphErrorCode::DuplicateEntry,
                "Duplicate node id in catalog: '" + node.id + "'");
        }
    }

    const std::size_t n = catalog_.nodes.size();
    prereq_indices_.assign(n, {});
    dependent_indices_.assign(n, {});
    prereq_edge_indices_in_.assign(n, {});
    prereq_edge_indices_out_.assign(n, {});
    bridge_edge_indices_out_.assign(n, {});
    bridge_edge_indices_in_.assign(n, {});

    std::unordered_set<std::string> seen_edges;
    for (std::size_t edge_idx = 0; edge_idx < catalog_.edges.size(); ++edge_idx) {
        const auto& edge = catalog_.edges[edge_idx];
        const auto from_it = node_index_by_id_.find(edge.from);
        if (from_it == node_index_by_id_.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                "Edge 'from' references unknown node '" + edge.from + "'");
        }
        const auto to_it = node_index_by_id_.find(edge.to);
        if (to_it == node_index_by_id_.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                "Edge 'to' references unknown node '" + edge.to + "'");
        }
        if (from_it->second == to_it->second) {
            if (edge.kind == EdgeKind::Prerequisite) {
                throw GraphError(
                    GraphErrorCode::CycleDetected,
                    "Prerequisite self-loop detected on node '" + edge.from + "'");
            }
            throw GraphError(
                GraphErrorCode::SchemaError,
                "Bridge self-loop forbidden on node '" + edge.from + "'");
        }

        const std::string key = make_edge_key(edge.from, edge.to, edge.kind);
        if (!seen_edges.insert(key).second) {
            throw GraphError(
                GraphErrorCode::DuplicateEntry,
                "Duplicate edge in catalog: " + edge.from + " -> " + edge.to +
                    " (" + std::string(to_string(edge.kind)) + ")");
        }

        const std::size_t u = from_it->second;
        const std::size_t v = to_it->second;
        if (edge.kind == EdgeKind::Prerequisite) {
            prereq_indices_[v].push_back(u);
            dependent_indices_[u].push_back(v);
            prereq_edge_indices_in_[v].push_back(edge_idx);
            prereq_edge_indices_out_[u].push_back(edge_idx);
        } else {
            bridge_edge_indices_out_[u].push_back(edge_idx);
            bridge_edge_indices_in_[v].push_back(edge_idx);
        }
    }

    // Validate linked_review_nodes & keep NodeDef::prerequisites aligned with indexed prerequisite edges.
    for (std::size_t i = 0; i < n; ++i) {
        auto& node = catalog_.nodes[i];
        if (node.review_primer.has_value()) {
            for (const auto& linked : node.review_primer->linked_review_nodes) {
                if (node_index_by_id_.find(linked.node_id) == node_index_by_id_.end()) {
                    throw GraphError(
                        GraphErrorCode::DanglingReference,
                        "Node '" + node.id + "' review_primer references unknown node '" + linked.node_id + "'");
                }
            }
        }
        node.prerequisites.clear();
        node.prerequisites.reserve(prereq_indices_[i].size());
        for (const std::size_t prereq_idx : prereq_indices_[i]) {
            node.prerequisites.push_back(catalog_.nodes[prereq_idx].id);
        }
    }
}

void ComplexityGraph::verify_acyclic_and_sort() {
    const std::size_t n = catalog_.nodes.size();
    std::vector<std::size_t> indegree(n, 0);
    for (std::size_t v = 0; v < n; ++v) {
        indegree[v] = prereq_indices_[v].size();
    }

    auto node_greater = [&](std::size_t a, std::size_t b) {
        const auto& na = catalog_.nodes[a];
        const auto& nb = catalog_.nodes[b];
        if (na.tier != nb.tier) {
            return na.tier > nb.tier;
        }
        return na.id > nb.id;
    };

    std::priority_queue<std::size_t, std::vector<std::size_t>, decltype(node_greater)> ready(node_greater);
    for (std::size_t i = 0; i < n; ++i) {
        if (indegree[i] == 0) {
            ready.push(i);
        }
    }

    topo_order_.clear();
    topo_order_.reserve(n);
    topo_rank_by_node_.assign(n, n);

    while (!ready.empty()) {
        const std::size_t u = ready.top();
        ready.pop();

        topo_rank_by_node_[u] = topo_order_.size();
        topo_order_.push_back(catalog_.nodes[u].id);

        for (const std::size_t v : dependent_indices_[u]) {
            if (--indegree[v] == 0) {
                ready.push(v);
            }
        }
    }

    if (topo_order_.size() == n) {
        return;
    }

    // Extract an explicit cycle path via 3-color DFS for a clear diagnostic message.
    std::vector<int> color(n, 0); // 0 = unvisited, 1 = visiting, 2 = visited
    std::vector<std::size_t> stack;
    std::vector<std::size_t> cycle_nodes;

    std::function<bool(std::size_t)> dfs = [&](std::size_t u) -> bool {
        color[u] = 1;
        stack.push_back(u);
        for (const std::size_t v : dependent_indices_[u]) {
            if (color[v] == 1) {
                const auto it = std::find(stack.begin(), stack.end(), v);
                if (it != stack.end()) {
                    cycle_nodes.assign(it, stack.end());
                    cycle_nodes.push_back(v);
                }
                return true;
            }
            if (color[v] == 0 && dfs(v)) {
                return true;
            }
        }
        stack.pop_back();
        color[u] = 2;
        return false;
    };

    for (std::size_t i = 0; i < n; ++i) {
        if (indegree[i] > 0 && color[i] == 0 && dfs(i)) {
            break;
        }
    }

    std::ostringstream oss;
    oss << "Prerequisite cycle detected";
    if (!cycle_nodes.empty()) {
        oss << ": ";
        for (std::size_t i = 0; i < cycle_nodes.size(); ++i) {
            if (i > 0) {
                oss << " -> ";
            }
            oss << catalog_.nodes[cycle_nodes[i]].id;
        }
    }
    throw GraphError(GraphErrorCode::CycleDetected, oss.str());
}

std::size_t ComplexityGraph::require_node_index(std::string_view node_id) const {
    const auto it = node_index_by_id_.find(std::string(node_id));
    if (it == node_index_by_id_.end()) {
        throw GraphError(
            GraphErrorCode::NodeNotFound,
            "Node not found: " + std::string(node_id));
    }
    return it->second;
}

bool ComplexityGraph::has_node(std::string_view node_id) const {
    return node_index_by_id_.find(std::string(node_id)) != node_index_by_id_.end();
}

const NodeDef& ComplexityGraph::get_node(std::string_view node_id) const {
    return catalog_.nodes[require_node_index(node_id)];
}

std::vector<std::string> ComplexityGraph::prerequisites_of(std::string_view node_id) const {
    const std::size_t idx = require_node_index(node_id);
    std::vector<std::string> result;
    result.reserve(prereq_indices_[idx].size());
    for (const std::size_t prereq_idx : prereq_indices_[idx]) {
        result.push_back(catalog_.nodes[prereq_idx].id);
    }
    return result;
}

std::vector<std::string> ComplexityGraph::dependents_of(std::string_view node_id) const {
    const std::size_t idx = require_node_index(node_id);
    std::vector<std::string> result;
    result.reserve(dependent_indices_[idx].size());
    for (const std::size_t dep_idx : dependent_indices_[idx]) {
        result.push_back(catalog_.nodes[dep_idx].id);
    }
    return result;
}

std::vector<EdgeDef> ComplexityGraph::outgoing_bridges(std::string_view node_id) const {
    const std::size_t idx = require_node_index(node_id);
    std::vector<EdgeDef> result;
    result.reserve(bridge_edge_indices_out_[idx].size());
    for (const std::size_t edge_idx : bridge_edge_indices_out_[idx]) {
        result.push_back(catalog_.edges[edge_idx]);
    }
    return result;
}

std::vector<EdgeDef> ComplexityGraph::incoming_bridges(std::string_view node_id) const {
    const std::size_t idx = require_node_index(node_id);
    std::vector<EdgeDef> result;
    result.reserve(bridge_edge_indices_in_[idx].size());
    for (const std::size_t edge_idx : bridge_edge_indices_in_[idx]) {
        result.push_back(catalog_.edges[edge_idx]);
    }
    return result;
}

std::vector<double> ComplexityGraph::build_mastery_vector(const ProgressSnapshot& snapshot) const {
    std::vector<double> masteries(catalog_.nodes.size(), 0.0);
    for (const auto& [node_id, progress] : snapshot.node_progress) {
        const auto it = node_index_by_id_.find(node_id);
        if (it != node_index_by_id_.end()) {
            masteries[it->second] = sanitize_unit(progress.mastery);
        }
    }
    return masteries;
}

std::vector<ComplexityGraph::NodeCardAggregate> ComplexityGraph::aggregate_cards(
    const ProgressSnapshot& snapshot) const {
    std::vector<NodeCardAggregate> agg(catalog_.nodes.size());
    for (const auto& card : snapshot.cards) {
        const auto it = node_index_by_id_.find(card.node_id);
        if (it == node_index_by_id_.end()) {
            continue;
        }
        NodeCardAggregate& entry = agg[it->second];
        ++entry.card_count;

        const bool is_due = (card.due_at_ms <= snapshot.now_ms);
        if (is_due) {
            ++entry.due_card_count;
        }
        if (!entry.next_due_at_ms.has_value() || card.due_at_ms < *entry.next_due_at_ms) {
            entry.next_due_at_ms = card.due_at_ms;
        }

        if (card.retrievability.has_value() && std::isfinite(*card.retrievability)) {
            const double r = sanitize_unit(*card.retrievability);
            if (!entry.min_any_retrievability.has_value() || r < *entry.min_any_retrievability) {
                entry.min_any_retrievability = r;
            }
            if (is_due) {
                if (!entry.min_due_retrievability.has_value() || r < *entry.min_due_retrievability) {
                    entry.min_due_retrievability = r;
                }
            }
        }
    }
    return agg;
}

EvaluatedEdge ComplexityGraph::evaluate_edge(
    const EdgeDef& edge,
    const std::vector<double>& masteries) const {
    const std::size_t u = node_index_by_id_.at(edge.from);
    const std::size_t v = node_index_by_id_.at(edge.to);
    const auto& from_node = catalog_.nodes[u];
    const auto& to_node = catalog_.nodes[v];

    const double from_m = masteries[u];
    const double to_m = masteries[v];

    EvaluatedEdge eval;
    eval.from = edge.from;
    eval.to = edge.to;
    eval.kind = edge.kind;
    eval.relation = edge.relation;
    eval.cross_tier = (from_node.tier != to_node.tier);
    eval.cross_subject = (from_node.subject != to_node.subject);
    eval.from_mastery = from_m;
    eval.to_mastery = to_m;
    eval.status = compute_edge_status(from_m, to_m);
    eval.illumination = compute_edge_illumination(edge.kind, from_m, to_m);
    eval.prerequisite_satisfied = (from_m >= kPrereqMasteryThreshold);
    eval.both_endpoints_mastered =
        (from_m >= kPrereqMasteryThreshold && to_m >= kPrereqMasteryThreshold);
    return eval;
}

MapState ComplexityGraph::evaluate_map_state(const ProgressSnapshot& snapshot) const {
    const std::vector<double> masteries = build_mastery_vector(snapshot);
    const std::vector<NodeCardAggregate> card_agg = aggregate_cards(snapshot);

    MapState state;
    state.version = catalog_.version;
    state.access_mode = catalog_.access_mode;
    state.prereq_mastery_threshold = kPrereqMasteryThreshold;
    state.active_profile_slug = snapshot.active_profile_slug;
    state.evaluated_at_ms = snapshot.now_ms;

    // Initialize tiers and subjects
    state.tiers.reserve(catalog_.tiers.size());
    std::vector<double> tier_mastery_sums(catalog_.tiers.size(), 0.0);
    for (const auto& t : catalog_.tiers) {
        EvaluatedTier et;
        et.tier = t.tier;
        et.name = t.name;
        et.color = t.color;
        state.tiers.push_back(std::move(et));
    }

    state.subjects.reserve(catalog_.subjects.size());
    std::vector<double> subject_mastery_sums(catalog_.subjects.size(), 0.0);
    for (const auto& s : catalog_.subjects) {
        EvaluatedSubject es;
        es.id = s.id;
        es.name = s.name;
        es.tier = s.tier;
        state.subjects.push_back(std::move(es));
    }

    // Evaluate every node (open-access invariant enforced unconditionally)
    state.nodes.reserve(catalog_.nodes.size());
    double overall_mastery_sum = 0.0;

    std::vector<std::pair<NodeRecommendation, std::size_t>> due_candidates;
    std::vector<std::pair<NodeRecommendation, std::size_t>> rec_candidates;

    for (std::size_t i = 0; i < catalog_.nodes.size(); ++i) {
        const auto& def = catalog_.nodes[i];
        const double mastery = masteries[i];
        const auto& cards = card_agg[i];

        EvaluatedNode en;
        en.id = def.id;
        en.title = def.title;
        en.subject = def.subject;
        en.tier = def.tier;
        en.status = def.status;
        en.has_full_content = def.has_full_content;
        en.granularity = def.granularity;
        en.estimated_study_minutes = def.estimated_study_minutes;
        en.is_fundamental_theorem = def.is_fundamental_theorem;
        if (def.systems_mapping.has_value()) {
            en.primary_lens = def.systems_mapping->primary_lens;
        }

        // Open-access non-linear learning invariant: NEVER hard-locked
        en.enterable = true;
        en.locked = false;

        en.mastery = mastery;
        en.glow = mastery;

        const auto prog_it = snapshot.node_progress.find(def.id);
        if (prog_it != snapshot.node_progress.end()) {
            en.attempts = std::max(0, prog_it->second.attempts);
            en.correct_attempts = std::max(0, prog_it->second.correct_attempts);
            en.primer_completed = prog_it->second.primer_completed;
            en.last_practiced_at_ms = prog_it->second.last_practiced_at_ms;
        }

        en.prerequisites = def.prerequisites;
        for (const std::size_t prereq_idx : prereq_indices_[i]) {
            if (masteries[prereq_idx] < kPrereqMasteryThreshold) {
                en.missing_prerequisites.push_back(catalog_.nodes[prereq_idx].id);
            }
        }
        en.missing_prereq_count = static_cast<int>(en.missing_prerequisites.size());
        en.prereqs_satisfied = (en.missing_prereq_count == 0);
        en.review_primer_recommended = !en.prereqs_satisfied;

        en.card_count = cards.card_count;
        en.due_card_count = cards.due_card_count;
        en.is_due = (cards.due_card_count > 0);
        en.next_due_at_ms = cards.next_due_at_ms;
        en.min_retrievability = en.is_due ? cards.min_due_retrievability : cards.min_any_retrievability;

        en.bridge_count = static_cast<int>(
            bridge_edge_indices_out_[i].size() + bridge_edge_indices_in_[i].size());

        // Aggregate summary, tier, and subject stats
        const bool is_mastered = (mastery >= kPrereqMasteryThreshold);
        const bool is_practiced = (mastery > 0.0 || en.attempts > 0);

        ++state.summary.total_nodes;
        if (def.has_full_content) {
            ++state.summary.ready_nodes;
        }
        if (is_practiced) {
            ++state.summary.practiced_nodes;
        }
        if (is_mastered) {
            ++state.summary.mastered_nodes;
        }
        overall_mastery_sum += mastery;
        state.summary.total_due_cards += en.due_card_count;
        if (en.is_due) {
            ++state.summary.due_node_count;
        }

        const std::size_t tier_pos = tier_index_by_num_.at(def.tier);
        auto& et = state.tiers[tier_pos];
        ++et.node_count;
        if (def.has_full_content) {
            ++et.ready_node_count;
        }
        if (is_practiced) {
            ++et.practiced_node_count;
        }
        if (is_mastered) {
            ++et.mastered_node_count;
        }
        tier_mastery_sums[tier_pos] += mastery;
        et.due_card_count += en.due_card_count;
        if (en.is_due) {
            ++et.due_node_count;
        }

        const std::size_t subj_pos = subject_index_by_id_.at(def.subject);
        auto& es = state.subjects[subj_pos];
        ++es.node_count;
        if (def.has_full_content) {
            ++es.ready_node_count;
        }
        if (is_mastered) {
            ++es.mastered_node_count;
        }
        subject_mastery_sums[subj_pos] += mastery;
        es.due_card_count += en.due_card_count;

        // Build due / recommendation candidates
        auto make_rec = [&](RecommendationReason reason) {
            NodeRecommendation rec;
            rec.node_id = en.id;
            rec.title = en.title;
            rec.subject = en.subject;
            rec.tier = en.tier;
            rec.status = en.status;
            rec.has_full_content = en.has_full_content;
            rec.reason = reason;
            rec.mastery = en.mastery;
            rec.due_card_count = en.due_card_count;
            rec.next_due_at_ms = en.next_due_at_ms;
            rec.min_retrievability = en.min_retrievability;
            rec.review_primer_recommended = en.review_primer_recommended;
            rec.missing_prereq_count = en.missing_prereq_count;
            rec.enterable = true;
            rec.priority_score = compute_priority_score(rec);
            return rec;
        };

        if (en.is_due) {
            auto due_rec = make_rec(RecommendationReason::DueReview);
            due_candidates.emplace_back(due_rec, topo_rank_by_node_[i]);
            rec_candidates.emplace_back(std::move(due_rec), topo_rank_by_node_[i]);
        } else if (mastery > 0.0 && mastery < kPrereqMasteryThreshold) {
            rec_candidates.emplace_back(make_rec(RecommendationReason::ContinueProgress), topo_rank_by_node_[i]);
        } else if (mastery <= 0.0 && en.prereqs_satisfied) {
            rec_candidates.emplace_back(make_rec(RecommendationReason::ReadyFrontier), topo_rank_by_node_[i]);
        } else if (mastery <= 0.0 && !en.prereqs_satisfied) {
            rec_candidates.emplace_back(make_rec(RecommendationReason::ExploreWithPrimer), topo_rank_by_node_[i]);
        }

        state.nodes.push_back(std::move(en));
    }

    // Finalize summary, tier, and subject illumination values
    if (state.summary.total_nodes > 0) {
        const double denom = static_cast<double>(state.summary.total_nodes);
        state.summary.overall_mastery = std::clamp(overall_mastery_sum / denom, 0.0, 1.0);
        const double mastered_ratio = static_cast<double>(state.summary.mastered_nodes) / denom;
        state.summary.overall_illumination =
            compute_collection_illumination(state.summary.overall_mastery, mastered_ratio);
    }

    for (std::size_t t = 0; t < state.tiers.size(); ++t) {
        auto& et = state.tiers[t];
        if (et.node_count > 0) {
            const double denom = static_cast<double>(et.node_count);
            et.average_mastery = std::clamp(tier_mastery_sums[t] / denom, 0.0, 1.0);
            et.mastered_ratio = static_cast<double>(et.mastered_node_count) / denom;
            et.illumination = compute_collection_illumination(et.average_mastery, et.mastered_ratio);
        }
    }

    for (std::size_t s = 0; s < state.subjects.size(); ++s) {
        auto& es = state.subjects[s];
        if (es.node_count > 0) {
            const double denom = static_cast<double>(es.node_count);
            es.average_mastery = std::clamp(subject_mastery_sums[s] / denom, 0.0, 1.0);
            const double mastered_ratio = static_cast<double>(es.mastered_node_count) / denom;
            es.illumination = compute_collection_illumination(es.average_mastery, mastered_ratio);
        }
    }

    // Evaluate all edges + bridge-only view
    state.edges.reserve(catalog_.edges.size());
    for (const auto& edge : catalog_.edges) {
        EvaluatedEdge evaluated = evaluate_edge(edge, masteries);
        if (evaluated.kind == EdgeKind::Bridge) {
            state.bridge_edges.push_back(evaluated);
        }
        state.edges.push_back(std::move(evaluated));
    }

    // Sort due_nodes
    std::sort(
        due_candidates.begin(),
        due_candidates.end(),
        [](const auto& lhs, const auto& rhs) {
            return due_recommendation_less(lhs.first, lhs.second, rhs.first, rhs.second);
        });
    state.due_nodes.reserve(due_candidates.size());
    for (auto& [rec, _] : due_candidates) {
        state.due_nodes.push_back(std::move(rec));
    }

    // Sort recommended_nodes with strict weak ordering across priority buckets
    std::sort(
        rec_candidates.begin(),
        rec_candidates.end(),
        [](const auto& lhs, const auto& rhs) {
            const auto& a = lhs.first;
            const auto& b = rhs.first;
            const int bucket_a = reason_bucket(a.reason);
            const int bucket_b = reason_bucket(b.reason);
            if (bucket_a != bucket_b) {
                return bucket_a < bucket_b;
            }
            if (a.reason == RecommendationReason::DueReview) {
                return due_recommendation_less(a, lhs.second, b, rhs.second);
            }
            if (a.has_full_content != b.has_full_content) {
                return a.has_full_content;
            }
            if (a.reason == RecommendationReason::ContinueProgress) {
                if (a.mastery != b.mastery) {
                    return a.mastery > b.mastery;
                }
            } else if (a.reason == RecommendationReason::ExploreWithPrimer) {
                if (a.missing_prereq_count != b.missing_prereq_count) {
                    return a.missing_prereq_count < b.missing_prereq_count;
                }
            }
            if (a.tier != b.tier) {
                return a.tier < b.tier;
            }
            if (lhs.second != rhs.second) {
                return lhs.second < rhs.second;
            }
            return a.node_id < b.node_id;
        });

    state.recommended_nodes.reserve(rec_candidates.size());
    for (auto& [rec, _] : rec_candidates) {
        state.recommended_nodes.push_back(std::move(rec));
    }
    if (!state.recommended_nodes.empty()) {
        state.next_recommended_node_id = state.recommended_nodes.front().node_id;
    }

    return state;
}

NodeDetail ComplexityGraph::evaluate_node_detail(
    std::string_view node_id,
    const ProgressSnapshot& snapshot) const {
    const std::size_t idx = require_node_index(node_id);
    const auto& def = catalog_.nodes[idx];
    const auto& subj = catalog_.subjects[subject_index_by_id_.at(def.subject)];
    const auto& tier = catalog_.tiers[tier_index_by_num_.at(def.tier)];

    const std::vector<double> masteries = build_mastery_vector(snapshot);
    const std::vector<NodeCardAggregate> card_agg = aggregate_cards(snapshot);
    const auto& cards = card_agg[idx];

    NodeDetail detail;
    detail.id = def.id;
    detail.title = def.title;
    detail.subject = def.subject;
    detail.subject_name = subj.name;
    detail.tier = def.tier;
    detail.tier_name = tier.name;
    detail.tier_color = tier.color;
    detail.status = def.status;
    detail.has_full_content = def.has_full_content;
    detail.granularity = def.granularity;
    detail.estimated_study_minutes = def.estimated_study_minutes;
    detail.is_fundamental_theorem = def.is_fundamental_theorem;
    detail.summary = def.summary;
    detail.readings_md = def.readings_md;
    detail.real_world_examples = def.real_world_examples;
    detail.cpp_reference = def.cpp_reference;
    detail.systems_mapping = def.systems_mapping;
    detail.template_ids = def.template_ids;

    detail.active_profile_slug = snapshot.active_profile_slug;
    detail.evaluated_at_ms = snapshot.now_ms;

    // Open-access invariant: ALWAYS enterable
    detail.enterable = true;
    detail.locked = false;

    detail.mastery = masteries[idx];
    detail.glow = masteries[idx];
    const auto prog_it = snapshot.node_progress.find(def.id);
    if (prog_it != snapshot.node_progress.end()) {
        detail.attempts = std::max(0, prog_it->second.attempts);
        detail.correct_attempts = std::max(0, prog_it->second.correct_attempts);
        detail.primer_completed = prog_it->second.primer_completed;
        detail.last_practiced_at_ms = prog_it->second.last_practiced_at_ms;
    }

    detail.card_count = cards.card_count;
    detail.due_card_count = cards.due_card_count;
    detail.is_due = (cards.due_card_count > 0);
    detail.next_due_at_ms = cards.next_due_at_ms;
    detail.min_retrievability =
        detail.is_due ? cards.min_due_retrievability : cards.min_any_retrievability;

    detail.prereq_mastery_threshold = kPrereqMasteryThreshold;

    // Enriched prerequisites
    detail.prerequisites.reserve(prereq_edge_indices_in_[idx].size());
    for (const std::size_t edge_idx : prereq_edge_indices_in_[idx]) {
        const auto& edge = catalog_.edges[edge_idx];
        const std::size_t p_idx = node_index_by_id_.at(edge.from);
        const auto& p_def = catalog_.nodes[p_idx];
        const double p_mastery = masteries[p_idx];
        const bool below = (p_mastery < kPrereqMasteryThreshold);
        if (below) {
            ++detail.missing_prereq_count;
        }

        RelatedPrereqNode rp;
        rp.node_id = p_def.id;
        rp.title = p_def.title;
        rp.subject = p_def.subject;
        rp.tier = p_def.tier;
        rp.mastery = p_mastery;
        rp.glow = p_mastery;
        rp.below_threshold = below;
        rp.enterable = true;
        rp.relation = edge.relation;
        detail.prerequisites.push_back(std::move(rp));
    }
    detail.review_primer_recommended = (detail.missing_prereq_count > 0);

    // Enriched dependents (outgoing prerequisite edges)
    detail.dependents.reserve(prereq_edge_indices_out_[idx].size());
    for (const std::size_t edge_idx : prereq_edge_indices_out_[idx]) {
        const auto& edge = catalog_.edges[edge_idx];
        const std::size_t d_idx = node_index_by_id_.at(edge.to);
        const auto& d_def = catalog_.nodes[d_idx];
        const double d_mastery = masteries[d_idx];

        RelatedPrereqNode dep;
        dep.node_id = d_def.id;
        dep.title = d_def.title;
        dep.subject = d_def.subject;
        dep.tier = d_def.tier;
        dep.mastery = d_mastery;
        dep.glow = d_mastery;
        dep.below_threshold = (d_mastery < kPrereqMasteryThreshold);
        dep.enterable = true;
        dep.relation = edge.relation;
        detail.dependents.push_back(std::move(dep));
    }

    // Enriched review_primer
    if (def.review_primer.has_value()) {
        detail.review_primer.recap_bullets = def.review_primer->recap_bullets;
        detail.review_primer.warmup_template_ids = def.review_primer->warmup_template_ids;
        detail.review_primer.linked_review_nodes.reserve(
            def.review_primer->linked_review_nodes.size());

        for (const auto& linked : def.review_primer->linked_review_nodes) {
            const std::size_t l_idx = node_index_by_id_.at(linked.node_id);
            const auto& l_def = catalog_.nodes[l_idx];
            const double l_mastery = masteries[l_idx];

            EvaluatedLinkedReviewNode elrn;
            elrn.node_id = l_def.id;
            elrn.title = l_def.title;
            elrn.subject = l_def.subject;
            elrn.tier = l_def.tier;
            elrn.why_it_matters = linked.why_it_matters;
            elrn.mastery = l_mastery;
            elrn.below_threshold = (l_mastery < kPrereqMasteryThreshold);
            elrn.enterable = true;
            detail.review_primer.linked_review_nodes.push_back(std::move(elrn));
        }
    }

    // Directional bridge edges (outgoing then incoming)
    auto append_bridge = [&](std::size_t edge_idx, std::string direction, std::size_t peer_idx) {
        const auto& edge = catalog_.edges[edge_idx];
        const auto& peer = catalog_.nodes[peer_idx];
        const EvaluatedEdge evaluated = evaluate_edge(edge, masteries);

        NodeBridgeDetail bd;
        bd.direction = std::move(direction);
        bd.peer_node_id = peer.id;
        bd.peer_title = peer.title;
        bd.peer_subject = peer.subject;
        bd.peer_tier = peer.tier;
        bd.relation = edge.relation;
        bd.peer_mastery = masteries[peer_idx];
        bd.status = evaluated.status;
        bd.illumination = evaluated.illumination;
        bd.cross_tier = evaluated.cross_tier;
        bd.cross_subject = evaluated.cross_subject;
        bd.both_endpoints_mastered = evaluated.both_endpoints_mastered;
        bd.enterable = true;
        detail.bridge_edges.push_back(std::move(bd));
    };

    for (const std::size_t edge_idx : bridge_edge_indices_out_[idx]) {
        const std::size_t peer_idx = node_index_by_id_.at(catalog_.edges[edge_idx].to);
        append_bridge(edge_idx, "outgoing", peer_idx);
    }
    for (const std::size_t edge_idx : bridge_edge_indices_in_[idx]) {
        const std::size_t peer_idx = node_index_by_id_.at(catalog_.edges[edge_idx].from);
        append_bridge(edge_idx, "incoming", peer_idx);
    }

    return detail;
}

} // namespace silicon_mind::graph
