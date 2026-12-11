#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace silicon_mind::graph {

inline constexpr double kPrereqMasteryThreshold = 0.70;
inline constexpr int kMinTier = 0;
inline constexpr int kMaxTier = 5;
inline constexpr std::string_view kOpenNonlinearAccessMode = "open_nonlinear";

enum class GraphErrorCode {
    IoError,
    ParseError,
    SchemaError,
    DuplicateEntry,
    DanglingReference,
    CycleDetected,
    ContentMismatch,
    NodeNotFound,
};

class GraphError : public std::runtime_error {
public:
    GraphError(GraphErrorCode code, const std::string& message)
        : std::runtime_error(message), code_(code) {}

    [[nodiscard]] GraphErrorCode code() const noexcept { return code_; }

private:
    GraphErrorCode code_;
};

// ---------------------------------------------------------------------------
// Static curriculum catalog definitions (loaded from content/)
// ---------------------------------------------------------------------------

struct TierDef {
    int tier = 0;
    std::string name;
    std::string color;
};

struct SubjectDef {
    std::string id;
    std::string name;
    int tier = 0;
};

enum class EdgeKind {
    Prerequisite,
    Bridge,
};

[[nodiscard]] inline constexpr std::string_view to_string(EdgeKind kind) noexcept {
    switch (kind) {
        case EdgeKind::Prerequisite:
            return "prerequisite";
        case EdgeKind::Bridge:
            return "bridge";
    }
    return "prerequisite";
}

struct EdgeDef {
    std::string from;
    std::string to;
    EdgeKind kind = EdgeKind::Prerequisite;
    std::string relation;
};

struct LinkedReviewNodeDef {
    std::string node_id;
    std::string why_it_matters;
};

struct ReviewPrimerDef {
    std::vector<std::string> recap_bullets;
    std::vector<LinkedReviewNodeDef> linked_review_nodes;
    std::vector<std::string> warmup_template_ids;
};

struct CppReferenceDef {
    std::string code;
    std::string big_o_time;
    std::string big_o_space;
    std::string explanation;
};

struct SystemsMappingDef {
    std::string primary_lens;
    std::vector<std::string> secondary_lenses;
    std::string hardware_concept;
    std::string memory_or_cpu_layer;
};

struct NodeDef {
    std::string id;
    std::string title;
    std::string subject;
    int tier = 0;
    std::string status;
    bool has_full_content = false;
    std::optional<std::string> file_rel_path;
    std::string granularity = "atomic";
    int estimated_study_minutes = 10;
    bool is_fundamental_theorem = false;
    std::string summary;
    std::optional<std::string> readings_md;
    std::vector<std::string> real_world_examples;
    std::vector<std::string> prerequisites;
    std::optional<ReviewPrimerDef> review_primer;
    std::optional<CppReferenceDef> cpp_reference;
    std::optional<SystemsMappingDef> systems_mapping;
    std::vector<std::string> template_ids;
};

struct GraphCatalog {
    std::string version;
    std::string access_mode;
    std::vector<TierDef> tiers;
    std::vector<SubjectDef> subjects;
    std::vector<NodeDef> nodes;
    std::vector<EdgeDef> edges;
};

// ---------------------------------------------------------------------------
// Pure progress input types (decoupled from persistence and scheduling engines)
// ---------------------------------------------------------------------------

struct NodeProgressInput {
    std::string node_id;
    double mastery = 0.0;
    int attempts = 0;
    int correct_attempts = 0;
    bool primer_completed = false;
    std::optional<std::int64_t> last_practiced_at_ms;
};

struct CardScheduleInput {
    std::string card_id;
    std::string node_id;
    std::string template_id;
    int state = 0;
    double difficulty = 0.0;
    double stability = 0.0;
    int reps = 0;
    int lapses = 0;
    std::optional<std::int64_t> last_review_at_ms;
    std::int64_t due_at_ms = 0;
    std::optional<double> retrievability;
};

struct ProgressSnapshot {
    std::optional<std::string> active_profile_slug;
    std::int64_t now_ms = 0;
    std::unordered_map<std::string, NodeProgressInput> node_progress;
    std::vector<CardScheduleInput> cards;
};

// ---------------------------------------------------------------------------
// Evaluated open-access atlas & node detail outputs
// ---------------------------------------------------------------------------

enum class EdgeStatus {
    Dim,
    Partial,
    Illuminated,
};

[[nodiscard]] inline constexpr std::string_view to_string(EdgeStatus status) noexcept {
    switch (status) {
        case EdgeStatus::Dim:
            return "dim";
        case EdgeStatus::Partial:
            return "partial";
        case EdgeStatus::Illuminated:
            return "illuminated";
    }
    return "dim";
}

enum class RecommendationReason {
    DueReview,
    ContinueProgress,
    ReadyFrontier,
    ExploreWithPrimer,
};

[[nodiscard]] inline constexpr std::string_view to_string(RecommendationReason reason) noexcept {
    switch (reason) {
        case RecommendationReason::DueReview:
            return "due_review";
        case RecommendationReason::ContinueProgress:
            return "continue_progress";
        case RecommendationReason::ReadyFrontier:
            return "ready_frontier";
        case RecommendationReason::ExploreWithPrimer:
            return "explore_with_primer";
    }
    return "ready_frontier";
}

struct EvaluatedNode {
    std::string id;
    std::string title;
    std::string subject;
    int tier = 0;
    std::string status;
    bool has_full_content = false;
    std::string granularity = "atomic";
    int estimated_study_minutes = 10;
    bool is_fundamental_theorem = false;
    std::optional<std::string> primary_lens;

    // Open-access invariant: NEVER hard-locked
    bool enterable = true;
    bool locked = false;

    double mastery = 0.0;
    double glow = 0.0;
    int attempts = 0;
    int correct_attempts = 0;
    bool primer_completed = false;
    std::optional<std::int64_t> last_practiced_at_ms;

    std::vector<std::string> prerequisites;
    std::vector<std::string> missing_prerequisites;
    int missing_prereq_count = 0;
    bool prereqs_satisfied = true;
    bool review_primer_recommended = false;

    int card_count = 0;
    int due_card_count = 0;
    bool is_due = false;
    std::optional<std::int64_t> next_due_at_ms;
    std::optional<double> min_retrievability;

    int bridge_count = 0;
};

struct EvaluatedEdge {
    std::string from;
    std::string to;
    EdgeKind kind = EdgeKind::Prerequisite;
    std::string relation;
    bool cross_tier = false;
    bool cross_subject = false;
    double from_mastery = 0.0;
    double to_mastery = 0.0;
    EdgeStatus status = EdgeStatus::Dim;
    double illumination = 0.0;
    bool prerequisite_satisfied = false;
    bool both_endpoints_mastered = false;
};

struct EvaluatedTier {
    int tier = 0;
    std::string name;
    std::string color;
    int node_count = 0;
    int ready_node_count = 0;
    int practiced_node_count = 0;
    int mastered_node_count = 0;
    double average_mastery = 0.0;
    double mastered_ratio = 0.0;
    double illumination = 0.0;
    int due_card_count = 0;
    int due_node_count = 0;
};

struct EvaluatedSubject {
    std::string id;
    std::string name;
    int tier = 0;
    int node_count = 0;
    int ready_node_count = 0;
    int mastered_node_count = 0;
    double average_mastery = 0.0;
    double illumination = 0.0;
    int due_card_count = 0;
};

struct NodeRecommendation {
    std::string node_id;
    std::string title;
    std::string subject;
    int tier = 0;
    std::string status;
    bool has_full_content = false;
    RecommendationReason reason = RecommendationReason::ReadyFrontier;
    double priority_score = 0.0;
    double mastery = 0.0;
    int due_card_count = 0;
    std::optional<std::int64_t> next_due_at_ms;
    std::optional<double> min_retrievability;
    bool review_primer_recommended = false;
    int missing_prereq_count = 0;
    bool enterable = true;
};

struct MapSummary {
    int total_nodes = 0;
    int ready_nodes = 0;
    int practiced_nodes = 0;
    int mastered_nodes = 0;
    double overall_mastery = 0.0;
    double overall_illumination = 0.0;
    int total_due_cards = 0;
    int due_node_count = 0;
};

struct MapState {
    std::string version;
    std::string access_mode;
    double prereq_mastery_threshold = kPrereqMasteryThreshold;
    std::optional<std::string> active_profile_slug;
    std::int64_t evaluated_at_ms = 0;
    MapSummary summary;
    std::vector<EvaluatedTier> tiers;
    std::vector<EvaluatedSubject> subjects;
    std::vector<EvaluatedNode> nodes;
    std::vector<EvaluatedEdge> edges;
    std::vector<EvaluatedEdge> bridge_edges;
    std::vector<NodeRecommendation> due_nodes;
    std::vector<NodeRecommendation> recommended_nodes;
    std::optional<std::string> next_recommended_node_id;
};

struct RelatedPrereqNode {
    std::string node_id;
    std::string title;
    std::string subject;
    int tier = 0;
    double mastery = 0.0;
    double glow = 0.0;
    bool below_threshold = true;
    bool enterable = true;
    std::string relation;
};

struct EvaluatedLinkedReviewNode {
    std::string node_id;
    std::string title;
    std::string subject;
    int tier = 0;
    std::string why_it_matters;
    double mastery = 0.0;
    bool below_threshold = true;
    bool enterable = true;
};

struct EvaluatedReviewPrimer {
    std::vector<std::string> recap_bullets;
    std::vector<EvaluatedLinkedReviewNode> linked_review_nodes;
    std::vector<std::string> warmup_template_ids;
};

struct NodeBridgeDetail {
    std::string direction; // "outgoing" or "incoming"
    std::string peer_node_id;
    std::string peer_title;
    std::string peer_subject;
    int peer_tier = 0;
    std::string relation;
    double peer_mastery = 0.0;
    EdgeStatus status = EdgeStatus::Dim;
    double illumination = 0.0;
    bool cross_tier = false;
    bool cross_subject = false;
    bool both_endpoints_mastered = false;
    bool enterable = true;
};

struct NodeDetail {
    std::string id;
    std::string title;
    std::string subject;
    std::string subject_name;
    int tier = 0;
    std::string tier_name;
    std::string tier_color;
    std::string status;
    bool has_full_content = false;
    std::string granularity = "atomic";
    int estimated_study_minutes = 10;
    bool is_fundamental_theorem = false;
    std::string summary;
    std::optional<std::string> readings_md;
    std::vector<std::string> real_world_examples;
    std::optional<CppReferenceDef> cpp_reference;
    std::optional<SystemsMappingDef> systems_mapping;
    std::vector<std::string> template_ids;

    std::optional<std::string> active_profile_slug;
    std::int64_t evaluated_at_ms = 0;

    // Open-access invariant: NEVER hard-locked
    bool enterable = true;
    bool locked = false;

    double mastery = 0.0;
    double glow = 0.0;
    int attempts = 0;
    int correct_attempts = 0;
    bool primer_completed = false;
    std::optional<std::int64_t> last_practiced_at_ms;

    int card_count = 0;
    int due_card_count = 0;
    bool is_due = false;
    std::optional<std::int64_t> next_due_at_ms;
    std::optional<double> min_retrievability;

    double prereq_mastery_threshold = kPrereqMasteryThreshold;
    bool review_primer_recommended = false;
    int missing_prereq_count = 0;
    std::vector<RelatedPrereqNode> prerequisites;
    std::vector<RelatedPrereqNode> dependents;
    EvaluatedReviewPrimer review_primer;
    std::vector<NodeBridgeDetail> bridge_edges;
};

// ---------------------------------------------------------------------------
// JSON Serialization (nlohmann::json ADL)
// ---------------------------------------------------------------------------

template <typename T>
inline nlohmann::json optional_to_json(const std::optional<T>& opt) {
    return opt.has_value() ? nlohmann::json(*opt) : nlohmann::json(nullptr);
}

inline void to_json(nlohmann::json& j, const CppReferenceDef& c) {
    j = nlohmann::json{
        {"code", c.code},
        {"big_o_time", c.big_o_time},
        {"big_o_space", c.big_o_space},
        {"explanation", c.explanation},
    };
}

inline void to_json(nlohmann::json& j, const SystemsMappingDef& s) {
    j = nlohmann::json{
        {"primary_lens", s.primary_lens},
        {"secondary_lenses", s.secondary_lenses},
        {"hardware_concept", s.hardware_concept},
        {"memory_or_cpu_layer", s.memory_or_cpu_layer},
    };
}

inline void to_json(nlohmann::json& j, const EvaluatedNode& n) {
    j = nlohmann::json{
        {"id", n.id},
        {"title", n.title},
        {"subject", n.subject},
        {"tier", n.tier},
        {"status", n.status},
        {"has_full_content", n.has_full_content},
        {"granularity", n.granularity},
        {"estimated_study_minutes", n.estimated_study_minutes},
        {"is_fundamental_theorem", n.is_fundamental_theorem},
        {"primary_lens", optional_to_json(n.primary_lens)},
        {"enterable", n.enterable},
        {"locked", n.locked},
        {"mastery", n.mastery},
        {"glow", n.glow},
        {"attempts", n.attempts},
        {"correct_attempts", n.correct_attempts},
        {"primer_completed", n.primer_completed},
        {"last_practiced_at_ms", optional_to_json(n.last_practiced_at_ms)},
        {"prerequisites", n.prerequisites},
        {"missing_prerequisites", n.missing_prerequisites},
        {"missing_prereq_count", n.missing_prereq_count},
        {"prereqs_satisfied", n.prereqs_satisfied},
        {"review_primer_recommended", n.review_primer_recommended},
        {"card_count", n.card_count},
        {"due_card_count", n.due_card_count},
        {"is_due", n.is_due},
        {"next_due_at_ms", optional_to_json(n.next_due_at_ms)},
        {"min_retrievability", optional_to_json(n.min_retrievability)},
        {"bridge_count", n.bridge_count},
    };
}

inline void to_json(nlohmann::json& j, const EvaluatedEdge& e) {
    j = nlohmann::json{
        {"from", e.from},
        {"to", e.to},
        {"kind", std::string(to_string(e.kind))},
        {"relation", e.relation},
        {"cross_tier", e.cross_tier},
        {"cross_subject", e.cross_subject},
        {"from_mastery", e.from_mastery},
        {"to_mastery", e.to_mastery},
        {"status", std::string(to_string(e.status))},
        {"illumination", e.illumination},
        {"prerequisite_satisfied", e.prerequisite_satisfied},
        {"both_endpoints_mastered", e.both_endpoints_mastered},
    };
}

inline void to_json(nlohmann::json& j, const EvaluatedTier& t) {
    j = nlohmann::json{
        {"tier", t.tier},
        {"name", t.name},
        {"color", t.color},
        {"node_count", t.node_count},
        {"ready_node_count", t.ready_node_count},
        {"practiced_node_count", t.practiced_node_count},
        {"mastered_node_count", t.mastered_node_count},
        {"average_mastery", t.average_mastery},
        {"mastered_ratio", t.mastered_ratio},
        {"illumination", t.illumination},
        {"due_card_count", t.due_card_count},
        {"due_node_count", t.due_node_count},
    };
}

inline void to_json(nlohmann::json& j, const EvaluatedSubject& s) {
    j = nlohmann::json{
        {"id", s.id},
        {"name", s.name},
        {"tier", s.tier},
        {"node_count", s.node_count},
        {"ready_node_count", s.ready_node_count},
        {"mastered_node_count", s.mastered_node_count},
        {"average_mastery", s.average_mastery},
        {"illumination", s.illumination},
        {"due_card_count", s.due_card_count},
    };
}

inline void to_json(nlohmann::json& j, const NodeRecommendation& r) {
    j = nlohmann::json{
        {"node_id", r.node_id},
        {"title", r.title},
        {"subject", r.subject},
        {"tier", r.tier},
        {"status", r.status},
        {"has_full_content", r.has_full_content},
        {"reason", std::string(to_string(r.reason))},
        {"priority_score", r.priority_score},
        {"mastery", r.mastery},
        {"due_card_count", r.due_card_count},
        {"next_due_at_ms", optional_to_json(r.next_due_at_ms)},
        {"min_retrievability", optional_to_json(r.min_retrievability)},
        {"review_primer_recommended", r.review_primer_recommended},
        {"missing_prereq_count", r.missing_prereq_count},
        {"enterable", r.enterable},
    };
}

inline void to_json(nlohmann::json& j, const MapSummary& s) {
    j = nlohmann::json{
        {"total_nodes", s.total_nodes},
        {"ready_nodes", s.ready_nodes},
        {"practiced_nodes", s.practiced_nodes},
        {"mastered_nodes", s.mastered_nodes},
        {"overall_mastery", s.overall_mastery},
        {"overall_illumination", s.overall_illumination},
        {"total_due_cards", s.total_due_cards},
        {"due_node_count", s.due_node_count},
    };
}

inline void to_json(nlohmann::json& j, const MapState& m) {
    j = nlohmann::json{
        {"version", m.version},
        {"access_mode", m.access_mode},
        {"prereq_mastery_threshold", m.prereq_mastery_threshold},
        {"active_profile_slug", optional_to_json(m.active_profile_slug)},
        {"evaluated_at_ms", m.evaluated_at_ms},
        {"summary", m.summary},
        {"tiers", m.tiers},
        {"subjects", m.subjects},
        {"nodes", m.nodes},
        {"edges", m.edges},
        {"bridge_edges", m.bridge_edges},
        {"due_nodes", m.due_nodes},
        {"recommended_nodes", m.recommended_nodes},
        {"next_recommended_node_id", optional_to_json(m.next_recommended_node_id)},
    };
}

inline void to_json(nlohmann::json& j, const RelatedPrereqNode& p) {
    j = nlohmann::json{
        {"node_id", p.node_id},
        {"title", p.title},
        {"subject", p.subject},
        {"tier", p.tier},
        {"mastery", p.mastery},
        {"glow", p.glow},
        {"below_threshold", p.below_threshold},
        {"enterable", p.enterable},
        {"relation", p.relation},
    };
}

inline void to_json(nlohmann::json& j, const EvaluatedLinkedReviewNode& l) {
    j = nlohmann::json{
        {"node_id", l.node_id},
        {"title", l.title},
        {"subject", l.subject},
        {"tier", l.tier},
        {"why_it_matters", l.why_it_matters},
        {"mastery", l.mastery},
        {"below_threshold", l.below_threshold},
        {"enterable", l.enterable},
    };
}

inline void to_json(nlohmann::json& j, const EvaluatedReviewPrimer& p) {
    j = nlohmann::json{
        {"recap_bullets", p.recap_bullets},
        {"linked_review_nodes", p.linked_review_nodes},
        {"warmup_template_ids", p.warmup_template_ids},
    };
}

inline void to_json(nlohmann::json& j, const NodeBridgeDetail& b) {
    j = nlohmann::json{
        {"direction", b.direction},
        {"peer_node_id", b.peer_node_id},
        {"peer_title", b.peer_title},
        {"peer_subject", b.peer_subject},
        {"peer_tier", b.peer_tier},
        {"relation", b.relation},
        {"peer_mastery", b.peer_mastery},
        {"status", std::string(to_string(b.status))},
        {"illumination", b.illumination},
        {"cross_tier", b.cross_tier},
        {"cross_subject", b.cross_subject},
        {"both_endpoints_mastered", b.both_endpoints_mastered},
        {"enterable", b.enterable},
    };
}

inline void to_json(nlohmann::json& j, const NodeDetail& d) {
    j = nlohmann::json{
        {"id", d.id},
        {"title", d.title},
        {"subject", d.subject},
        {"subject_name", d.subject_name},
        {"tier", d.tier},
        {"tier_name", d.tier_name},
        {"tier_color", d.tier_color},
        {"status", d.status},
        {"has_full_content", d.has_full_content},
        {"granularity", d.granularity},
        {"estimated_study_minutes", d.estimated_study_minutes},
        {"is_fundamental_theorem", d.is_fundamental_theorem},
        {"summary", d.summary},
        {"readings_md", optional_to_json(d.readings_md)},
        {"real_world_examples", d.real_world_examples},
        {"cpp_reference", optional_to_json(d.cpp_reference)},
        {"systems_mapping", optional_to_json(d.systems_mapping)},
        {"template_ids", d.template_ids},
        {"active_profile_slug", optional_to_json(d.active_profile_slug)},
        {"evaluated_at_ms", d.evaluated_at_ms},
        {"enterable", d.enterable},
        {"locked", d.locked},
        {"mastery", d.mastery},
        {"glow", d.glow},
        {"attempts", d.attempts},
        {"correct_attempts", d.correct_attempts},
        {"primer_completed", d.primer_completed},
        {"last_practiced_at_ms", optional_to_json(d.last_practiced_at_ms)},
        {"card_count", d.card_count},
        {"due_card_count", d.due_card_count},
        {"is_due", d.is_due},
        {"next_due_at_ms", optional_to_json(d.next_due_at_ms)},
        {"min_retrievability", optional_to_json(d.min_retrievability)},
        {"prereq_mastery_threshold", d.prereq_mastery_threshold},
        {"review_primer_recommended", d.review_primer_recommended},
        {"missing_prereq_count", d.missing_prereq_count},
        {"prerequisites", d.prerequisites},
        {"dependents", d.dependents},
        {"review_primer", d.review_primer},
        {"bridge_edges", d.bridge_edges},
    };
}

} // namespace silicon_mind::graph
