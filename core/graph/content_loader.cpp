#include "graph/content_loader.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace silicon_mind::graph {

namespace {

constexpr std::array<std::string_view, 3> kValidGranularities = {
    "atomic",
    "theorem_capstone",
    "bridge_synthesis",
};

constexpr std::array<std::string_view, 6> kValidVisualizers = {
    "memory_stack_grid",
    "bit_register_viewer",
    "cpu_pipeline_asm",
    "big_o_plotter",
    "graph_tree_canvas",
    "math_vector_plane",
};

constexpr std::array<std::string_view, 10> kValidMemoryLayers = {
    "registers",
    "l1_l2_cache",
    "stack",
    "heap",
    "virtual_memory",
    "os_kernel",
    "alu_gates",
    "gpu_pipeline",
    "instruction_pipeline",
    "binary_size",
};

template <std::size_t N>
bool contains_sv(const std::array<std::string_view, N>& values, std::string_view target) {
    return std::find(values.begin(), values.end(), target) != values.end();
}

std::string path_to_utf8(const std::filesystem::path& path) {
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

nlohmann::json read_json_file(const std::filesystem::path& file_path) {
    std::ifstream in(file_path, std::ios::binary);
    if (!in.is_open()) {
        throw GraphError(
            GraphErrorCode::IoError,
            "Failed to open JSON file: " + path_to_utf8(file_path));
    }

    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        throw GraphError(
            GraphErrorCode::IoError,
            "Failed to read JSON file: " + path_to_utf8(file_path));
    }

    try {
        return nlohmann::json::parse(buffer.str());
    } catch (const nlohmann::json::parse_error& ex) {
        throw GraphError(
            GraphErrorCode::ParseError,
            "JSON parse error in " + path_to_utf8(file_path) + ": " + ex.what());
    }
}

const nlohmann::json& require_field(
    const nlohmann::json& obj,
    std::string_view key,
    std::string_view context) {
    const std::string key_str(key);
    if (!obj.is_object() || !obj.contains(key_str)) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": missing required field '" + key_str + "'");
    }
    return obj.at(key_str);
}

std::string require_string(
    const nlohmann::json& obj,
    std::string_view key,
    std::string_view context,
    std::size_t min_length = 1) {
    const auto& val = require_field(obj, key, context);
    if (!val.is_string()) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be a string");
    }
    const std::string str = val.get<std::string>();
    if (str.size() < min_length) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' is shorter than minimum length");
    }
    return str;
}

int require_int(const nlohmann::json& obj, std::string_view key, std::string_view context) {
    const auto& val = require_field(obj, key, context);
    if (!val.is_number_integer()) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be an integer");
    }
    return val.get<int>();
}

bool require_bool(const nlohmann::json& obj, std::string_view key, std::string_view context) {
    const auto& val = require_field(obj, key, context);
    if (!val.is_boolean()) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be a boolean");
    }
    return val.get<bool>();
}

const nlohmann::json& require_array(
    const nlohmann::json& obj,
    std::string_view key,
    std::string_view context) {
    const auto& val = require_field(obj, key, context);
    if (!val.is_array()) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be an array");
    }
    return val;
}

const nlohmann::json& require_object(
    const nlohmann::json& obj,
    std::string_view key,
    std::string_view context) {
    const auto& val = require_field(obj, key, context);
    if (!val.is_object()) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be an object");
    }
    return val;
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

bool is_path_within(const std::filesystem::path& child, const std::filesystem::path& parent) {
    std::error_code ec;
    const auto rel = std::filesystem::relative(child, parent, ec);
    if (ec || rel.empty()) {
        return false;
    }
    for (const auto& part : rel) {
        if (part == "..") {
            return false;
        }
    }
    return !rel.is_absolute();
}

std::filesystem::path resolve_safe_node_path(
    const std::filesystem::path& content_dir,
    std::string_view raw_file_path,
    std::string_view context) {
    if (raw_file_path.empty()) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": node 'file' path must not be empty");
    }

    // Reject Windows drive prefixes, UNC paths, leading slashes, or parent traversal.
    if (raw_file_path.front() == '/' || raw_file_path.front() == '\\' ||
        (raw_file_path.size() >= 2 && raw_file_path[1] == ':')) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": node 'file' path must be relative: " + std::string(raw_file_path));
    }

    std::string normalized(raw_file_path);
    std::replace(normalized.begin(), normalized.end(), '\\', '/');

    std::filesystem::path rel_path(normalized);
    if (rel_path.is_absolute()) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": node 'file' path must be relative: " + normalized);
    }

    for (const auto& component : rel_path) {
        if (component == "..") {
            throw GraphError(
                GraphErrorCode::SchemaError,
                std::string(context) + ": node 'file' path must not contain '..': " + normalized);
        }
    }

    // graph_edges.json uses repo-relative "content/subjects/..." paths; strip leading "content/".
    constexpr std::string_view kContentPrefix = "content/";
    if (normalized.rfind(kContentPrefix, 0) == 0) {
        rel_path = std::filesystem::path(normalized.substr(kContentPrefix.size()));
    }

    std::error_code ec;
    const auto canonical_root = std::filesystem::weakly_canonical(content_dir, ec);
    const auto candidate = std::filesystem::weakly_canonical(content_dir / rel_path, ec);
    if (ec || !is_path_within(candidate, canonical_root)) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            std::string(context) + ": node 'file' path escapes content directory: " + normalized);
    }

    return candidate;
}

struct ParsedNodeFile {
    NodeDef node;
    std::vector<std::pair<std::string, std::string>> bridge_edges; // (target, relation)
};

ParsedNodeFile parse_node_file(
    const std::filesystem::path& file_path,
    const std::filesystem::path& content_dir,
    const std::string& manifest_status) {
    const std::string context = path_to_utf8(file_path);
    const nlohmann::json doc = read_json_file(file_path);
    if (!doc.is_object()) {
        throw GraphError(GraphErrorCode::SchemaError, context + ": root must be a JSON object");
    }

    ParsedNodeFile parsed;
    NodeDef& node = parsed.node;

    node.id = require_string(doc, "id", context);
    if (!ContentLoader::is_valid_node_id(node.id)) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            context + ": invalid node id format '" + node.id + "'");
    }

    node.title = require_string(doc, "title", context, 3);
    if (node.title.size() > 100) {
        throw GraphError(GraphErrorCode::SchemaError, context + ": title exceeds 100 characters");
    }

    node.subject = require_string(doc, "subject", context);
    node.tier = require_int(doc, "tier", context);
    if (node.tier < kMinTier || node.tier > kMaxTier) {
        throw GraphError(GraphErrorCode::SchemaError, context + ": tier must be in [0, 5]");
    }

    node.granularity = require_string(doc, "granularity", context);
    if (!contains_sv(kValidGranularities, node.granularity)) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            context + ": invalid granularity '" + node.granularity + "'");
    }

    if (doc.contains("estimated_study_minutes") && !doc.at("estimated_study_minutes").is_null()) {
        const int minutes = require_int(doc, "estimated_study_minutes", context);
        if (minutes < 3 || minutes > 45) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ": estimated_study_minutes must be in [3, 45]");
        }
        node.estimated_study_minutes = minutes;
    }

    node.is_fundamental_theorem = require_bool(doc, "is_fundamental_theorem", context);
    node.summary = require_string(doc, "summary", context, 10);

    if (doc.contains("readings_md") && !doc.at("readings_md").is_null()) {
        node.readings_md = require_string(doc, "readings_md", context, 0);
    }

    if (doc.contains("real_world_examples") && !doc.at("real_world_examples").is_null()) {
        const auto& examples = require_array(doc, "real_world_examples", context);
        for (const auto& ex : examples) {
            if (!ex.is_string()) {
                throw GraphError(
                    GraphErrorCode::SchemaError,
                    context + ": real_world_examples items must be strings");
            }
            node.real_world_examples.push_back(ex.get<std::string>());
        }
    }

    // prerequisites[]
    const auto& prereqs = require_array(doc, "prerequisites", context);
    std::unordered_set<std::string> seen_prereqs;
    for (const auto& item : prereqs) {
        if (!item.is_string()) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ": prerequisites items must be strings");
        }
        const std::string prereq_id = item.get<std::string>();
        if (!ContentLoader::is_valid_node_id(prereq_id)) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ": invalid prerequisite id '" + prereq_id + "'");
        }
        if (seen_prereqs.insert(prereq_id).second) {
            node.prerequisites.push_back(prereq_id);
        }
    }

    // review_primer
    const auto& primer_json = require_object(doc, "review_primer", context);
    ReviewPrimerDef primer;
    const auto& bullets = require_array(primer_json, "recap_bullets", context + ".review_primer");
    if (bullets.empty() || bullets.size() > 6) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            context + ".review_primer: recap_bullets must contain 1..6 items");
    }
    for (const auto& b : bullets) {
        if (!b.is_string() || b.get<std::string>().size() < 5) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ".review_primer: each recap_bullet must be a string of length >= 5");
        }
        primer.recap_bullets.push_back(b.get<std::string>());
    }

    const auto& linked = require_array(primer_json, "linked_review_nodes", context + ".review_primer");
    for (const auto& item : linked) {
        if (!item.is_object()) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ".review_primer.linked_review_nodes: items must be objects");
        }
        LinkedReviewNodeDef lrn;
        lrn.node_id = require_string(item, "node_id", context + ".review_primer.linked_review_nodes");
        if (!ContentLoader::is_valid_node_id(lrn.node_id)) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ".review_primer.linked_review_nodes: invalid node_id '" + lrn.node_id + "'");
        }
        lrn.why_it_matters = require_string(
            item,
            "why_it_matters",
            context + ".review_primer.linked_review_nodes",
            5);
        primer.linked_review_nodes.push_back(std::move(lrn));
    }

    const auto& warmups = require_array(primer_json, "warmup_template_ids", context + ".review_primer");
    for (const auto& w : warmups) {
        if (!w.is_string()) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ".review_primer.warmup_template_ids: items must be strings");
        }
        primer.warmup_template_ids.push_back(w.get<std::string>());
    }
    node.review_primer = std::move(primer);

    // bridge_edges[]
    const auto& bridges = require_array(doc, "bridge_edges", context);
    for (const auto& item : bridges) {
        if (!item.is_object()) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ".bridge_edges: items must be objects");
        }
        const std::string target = require_string(item, "target", context + ".bridge_edges");
        if (!ContentLoader::is_valid_node_id(target)) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ".bridge_edges: invalid target id '" + target + "'");
        }
        const std::string relation = require_string(item, "relation", context + ".bridge_edges", 3);
        parsed.bridge_edges.emplace_back(target, relation);
    }

    // cpp_reference
    const auto& cpp_json = require_object(doc, "cpp_reference", context);
    CppReferenceDef cpp_ref;
    cpp_ref.code = require_string(cpp_json, "code", context + ".cpp_reference", 10);
    cpp_ref.big_o_time = require_string(cpp_json, "big_o_time", context + ".cpp_reference", 0);
    cpp_ref.big_o_space = require_string(cpp_json, "big_o_space", context + ".cpp_reference", 0);
    cpp_ref.explanation = require_string(cpp_json, "explanation", context + ".cpp_reference", 0);
    node.cpp_reference = std::move(cpp_ref);

    // systems_mapping
    const auto& sys_json = require_object(doc, "systems_mapping", context);
    SystemsMappingDef sys_map;
    sys_map.primary_lens = require_string(sys_json, "primary_lens", context + ".systems_mapping");
    if (!contains_sv(kValidVisualizers, sys_map.primary_lens)) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            context + ".systems_mapping: unknown primary_lens '" + sys_map.primary_lens + "'");
    }
    if (sys_json.contains("secondary_lenses") && !sys_json.at("secondary_lenses").is_null()) {
        const auto& secondary = require_array(sys_json, "secondary_lenses", context + ".systems_mapping");
        for (const auto& lens : secondary) {
            if (!lens.is_string() || !contains_sv(kValidVisualizers, lens.get<std::string>())) {
                throw GraphError(
                    GraphErrorCode::SchemaError,
                    context + ".systems_mapping: invalid secondary_lenses entry");
            }
            sys_map.secondary_lenses.push_back(lens.get<std::string>());
        }
    }
    sys_map.hardware_concept = require_string(sys_json, "hardware_concept", context + ".systems_mapping", 10);
    sys_map.memory_or_cpu_layer = require_string(sys_json, "memory_or_cpu_layer", context + ".systems_mapping");
    if (!contains_sv(kValidMemoryLayers, sys_map.memory_or_cpu_layer)) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            context + ".systems_mapping: unknown memory_or_cpu_layer '" + sys_map.memory_or_cpu_layer + "'");
    }
    node.systems_mapping = std::move(sys_map);

    // template_ids[]
    const auto& templates = require_array(doc, "template_ids", context);
    if (templates.empty()) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            context + ": template_ids must contain at least 1 entry");
    }
    for (const auto& tid : templates) {
        if (!tid.is_string() || tid.get<std::string>().size() < 3) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                context + ": template_ids entries must be strings of length >= 3");
        }
        node.template_ids.push_back(tid.get<std::string>());
    }

    node.status = manifest_status;
    node.has_full_content = true;

    std::error_code ec;
    const auto rel = std::filesystem::relative(file_path, content_dir, ec);
    if (!ec) {
        std::string rel_str = path_to_utf8(rel);
        std::replace(rel_str.begin(), rel_str.end(), '\\', '/');
        node.file_rel_path = "content/" + rel_str;
    }

    return parsed;
}

} // namespace

bool ContentLoader::is_valid_identifier(std::string_view id) {
    if (id.empty()) {
        return false;
    }
    for (const char ch : id) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        const bool ok =
            (uch >= 'a' && uch <= 'z') ||
            (uch >= '0' && uch <= '9') ||
            uch == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool ContentLoader::is_valid_node_id(std::string_view node_id) {
    const std::size_t dot = node_id.find('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 >= node_id.size()) {
        return false;
    }
    if (node_id.find('.', dot + 1) != std::string_view::npos) {
        return false;
    }
    return is_valid_identifier(node_id.substr(0, dot)) &&
           is_valid_identifier(node_id.substr(dot + 1));
}

std::string ContentLoader::humanize_node_slug(std::string_view node_id) {
    const std::size_t dot = node_id.find('.');
    const std::string_view slug =
        (dot != std::string_view::npos && dot + 1 < node_id.size())
            ? node_id.substr(dot + 1)
            : node_id;

    std::string title;
    title.reserve(slug.size());
    bool capitalize_next = true;
    for (const char ch : slug) {
        if (ch == '_' || ch == '-') {
            if (!title.empty() && title.back() != ' ') {
                title.push_back(' ');
            }
            capitalize_next = true;
        } else {
            const unsigned char uch = static_cast<unsigned char>(ch);
            if (capitalize_next) {
                title.push_back(static_cast<char>(std::toupper(uch)));
                capitalize_next = false;
            } else {
                title.push_back(ch);
            }
        }
    }
    return title;
}

GraphCatalog ContentLoader::load_from_directory(const std::filesystem::path& content_dir) {
    std::error_code ec;
    if (!std::filesystem::exists(content_dir, ec) || !std::filesystem::is_directory(content_dir, ec)) {
        throw GraphError(
            GraphErrorCode::IoError,
            "Content directory does not exist: " + path_to_utf8(content_dir));
    }

    const std::filesystem::path manifest_path = content_dir / "graph_edges.json";
    const std::string manifest_ctx = path_to_utf8(manifest_path);
    const nlohmann::json manifest = read_json_file(manifest_path);
    if (!manifest.is_object()) {
        throw GraphError(GraphErrorCode::SchemaError, manifest_ctx + ": root must be a JSON object");
    }

    GraphCatalog catalog;
    catalog.version = require_string(manifest, "version", manifest_ctx);
    catalog.access_mode = require_string(manifest, "access_mode", manifest_ctx);
    if (catalog.access_mode != kOpenNonlinearAccessMode) {
        throw GraphError(
            GraphErrorCode::SchemaError,
            manifest_ctx + ": access_mode must be \"open_nonlinear\", got \"" + catalog.access_mode + "\"");
    }

    // 1. Parse tiers[]
    const auto& tiers_json = require_array(manifest, "tiers", manifest_ctx);
    if (tiers_json.empty()) {
        throw GraphError(GraphErrorCode::SchemaError, manifest_ctx + ": tiers must not be empty");
    }
    std::unordered_set<int> known_tiers;
    for (const auto& t : tiers_json) {
        if (!t.is_object()) {
            throw GraphError(GraphErrorCode::SchemaError, manifest_ctx + ": tiers items must be objects");
        }
        TierDef tier;
        tier.tier = require_int(t, "tier", manifest_ctx + ".tiers");
        if (tier.tier < kMinTier || tier.tier > kMaxTier) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                manifest_ctx + ".tiers: tier index out of range [0, 5]");
        }
        if (!known_tiers.insert(tier.tier).second) {
            throw GraphError(
                GraphErrorCode::DuplicateEntry,
                manifest_ctx + ".tiers: duplicate tier " + std::to_string(tier.tier));
        }
        tier.name = require_string(t, "name", manifest_ctx + ".tiers");
        tier.color = require_string(t, "color", manifest_ctx + ".tiers");
        catalog.tiers.push_back(std::move(tier));
    }
    std::sort(
        catalog.tiers.begin(),
        catalog.tiers.end(),
        [](const TierDef& a, const TierDef& b) { return a.tier < b.tier; });

    // 2. Parse subjects[]
    const auto& subjects_json = require_array(manifest, "subjects", manifest_ctx);
    if (subjects_json.empty()) {
        throw GraphError(GraphErrorCode::SchemaError, manifest_ctx + ": subjects must not be empty");
    }
    std::unordered_map<std::string, int> subject_tier_by_id;
    for (const auto& s : subjects_json) {
        if (!s.is_object()) {
            throw GraphError(GraphErrorCode::SchemaError, manifest_ctx + ": subjects items must be objects");
        }
        SubjectDef subj;
        subj.id = require_string(s, "id", manifest_ctx + ".subjects");
        if (!is_valid_identifier(subj.id)) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                manifest_ctx + ".subjects: invalid subject id '" + subj.id + "'");
        }
        subj.name = require_string(s, "name", manifest_ctx + ".subjects");
        subj.tier = require_int(s, "tier", manifest_ctx + ".subjects");
        if (known_tiers.find(subj.tier) == known_tiers.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                manifest_ctx + ".subjects: subject '" + subj.id + "' references unknown tier " +
                    std::to_string(subj.tier));
        }
        if (!subject_tier_by_id.emplace(subj.id, subj.tier).second) {
            throw GraphError(
                GraphErrorCode::DuplicateEntry,
                manifest_ctx + ".subjects: duplicate subject id '" + subj.id + "'");
        }
        catalog.subjects.push_back(std::move(subj));
    }

    // 3. Parse manifest nodes[]
    struct ManifestNodeEntry {
        std::string id;
        std::string subject;
        int tier = 0;
        std::string status;
        std::optional<std::string> file;
    };

    const auto& nodes_json = require_array(manifest, "nodes", manifest_ctx);
    std::vector<ManifestNodeEntry> manifest_nodes;
    manifest_nodes.reserve(nodes_json.size());
    std::unordered_map<std::string, std::size_t> manifest_index_by_id;

    for (const auto& n : nodes_json) {
        if (!n.is_object()) {
            throw GraphError(GraphErrorCode::SchemaError, manifest_ctx + ": nodes items must be objects");
        }
        ManifestNodeEntry entry;
        entry.id = require_string(n, "id", manifest_ctx + ".nodes");
        if (!is_valid_node_id(entry.id)) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                manifest_ctx + ".nodes: invalid node id '" + entry.id + "'");
        }
        entry.subject = require_string(n, "subject", manifest_ctx + ".nodes");
        const auto subj_it = subject_tier_by_id.find(entry.subject);
        if (subj_it == subject_tier_by_id.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                manifest_ctx + ".nodes: node '" + entry.id + "' references unknown subject '" +
                    entry.subject + "'");
        }
        entry.tier = require_int(n, "tier", manifest_ctx + ".nodes");
        if (known_tiers.find(entry.tier) == known_tiers.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                manifest_ctx + ".nodes: node '" + entry.id + "' references unknown tier " +
                    std::to_string(entry.tier));
        }
        if (entry.tier != subj_it->second) {
            throw GraphError(
                GraphErrorCode::ContentMismatch,
                manifest_ctx + ".nodes: node '" + entry.id + "' tier (" + std::to_string(entry.tier) +
                    ") does not match subject '" + entry.subject + "' tier (" +
                    std::to_string(subj_it->second) + ")");
        }
        entry.status = require_string(n, "status", manifest_ctx + ".nodes");
        if (n.contains("file") && !n.at("file").is_null()) {
            entry.file = require_string(n, "file", manifest_ctx + ".nodes");
        }
        if (entry.status == "ready" && !entry.file.has_value()) {
            throw GraphError(
                GraphErrorCode::SchemaError,
                manifest_ctx + ".nodes: node '" + entry.id + "' has status \"ready\" but no 'file' path");
        }

        const std::size_t idx = manifest_nodes.size();
        if (!manifest_index_by_id.emplace(entry.id, idx).second) {
            throw GraphError(
                GraphErrorCode::DuplicateEntry,
                manifest_ctx + ".nodes: duplicate node id '" + entry.id + "'");
        }
        manifest_nodes.push_back(std::move(entry));
    }

    // 4. Parse manifest edges[]
    const auto& edges_json = require_array(manifest, "edges", manifest_ctx);
    std::unordered_map<std::string, std::size_t> edge_index_by_key;

    auto upsert_edge = [&](const EdgeDef& edge, bool reject_duplicate, std::string_view source_ctx) {
        if (manifest_index_by_id.find(edge.from) == manifest_index_by_id.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                std::string(source_ctx) + ": edge 'from' references unknown node '" + edge.from + "'");
        }
        if (manifest_index_by_id.find(edge.to) == manifest_index_by_id.end()) {
            throw GraphError(
                GraphErrorCode::DanglingReference,
                std::string(source_ctx) + ": edge 'to' references unknown node '" + edge.to + "'");
        }
        if (edge.from == edge.to) {
            if (edge.kind == EdgeKind::Prerequisite) {
                throw GraphError(
                    GraphErrorCode::CycleDetected,
                    std::string(source_ctx) + ": prerequisite self-loop detected on node '" + edge.from + "'");
            }
            throw GraphError(
                GraphErrorCode::SchemaError,
                std::string(source_ctx) + ": bridge self-loop forbidden on node '" + edge.from + "'");
        }

        const std::string key = make_edge_key(edge.from, edge.to, edge.kind);
        const auto existing_it = edge_index_by_key.find(key);
        if (existing_it != edge_index_by_key.end()) {
            if (reject_duplicate) {
                throw GraphError(
                    GraphErrorCode::DuplicateEntry,
                    std::string(source_ctx) + ": duplicate edge " + edge.from + " -> " + edge.to +
                        " (" + std::string(to_string(edge.kind)) + ")");
            }
            // Safeguard #2: Preserve any existing non-empty relation string; only fill if currently empty.
            EdgeDef& existing = catalog.edges[existing_it->second];
            if (existing.relation.empty() && !edge.relation.empty()) {
                existing.relation = edge.relation;
            }
            return;
        }

        edge_index_by_key.emplace(key, catalog.edges.size());
        catalog.edges.push_back(edge);
    };

    for (const auto& e : edges_json) {
        if (!e.is_object()) {
            throw GraphError(GraphErrorCode::SchemaError, manifest_ctx + ": edges items must be objects");
        }
        EdgeDef edge;
        edge.from = require_string(e, "from", manifest_ctx + ".edges");
        edge.to = require_string(e, "to", manifest_ctx + ".edges");
        const std::string kind_str = require_string(e, "kind", manifest_ctx + ".edges");
        if (kind_str == "prerequisite") {
            edge.kind = EdgeKind::Prerequisite;
        } else if (kind_str == "bridge") {
            edge.kind = EdgeKind::Bridge;
        } else {
            throw GraphError(
                GraphErrorCode::SchemaError,
                manifest_ctx + ".edges: invalid edge kind '" + kind_str + "'");
        }
        if (e.contains("relation") && !e.at("relation").is_null()) {
            edge.relation = require_string(e, "relation", manifest_ctx + ".edges", 0);
        }
        upsert_edge(edge, /*reject_duplicate=*/true, manifest_ctx + ".edges");
    }

    // 5. Discover any node JSON files under <content_dir>/subjects/*/nodes/*.json
    std::unordered_map<std::string, std::filesystem::path> discovered_files_by_id;
    const std::filesystem::path subjects_dir = content_dir / "subjects";
    if (std::filesystem::exists(subjects_dir, ec) && std::filesystem::is_directory(subjects_dir, ec)) {
        std::vector<std::filesystem::path> subject_entries;
        for (const auto& s_entry : std::filesystem::directory_iterator(subjects_dir, ec)) {
            if (ec) {
                break;
            }
            std::error_code is_dir_ec;
            if (s_entry.is_directory(is_dir_ec) && !is_dir_ec) {
                subject_entries.push_back(s_entry.path());
            }
        }
        std::sort(subject_entries.begin(), subject_entries.end());

        for (const auto& subj_path : subject_entries) {
            const std::filesystem::path nodes_dir = subj_path / "nodes";
            std::error_code nd_ec;
            if (!std::filesystem::exists(nodes_dir, nd_ec) || !std::filesystem::is_directory(nodes_dir, nd_ec)) {
                continue;
            }
            std::vector<std::filesystem::path> node_files;
            for (const auto& f_entry : std::filesystem::directory_iterator(nodes_dir, nd_ec)) {
                if (nd_ec) {
                    break;
                }
                std::error_code f_ec;
                if (f_entry.is_regular_file(f_ec) && !f_ec &&
                    path_to_utf8(f_entry.path().extension()) == ".json") {
                    node_files.push_back(f_entry.path());
                }
            }
            std::sort(node_files.begin(), node_files.end());

            for (const auto& node_file : node_files) {
                const nlohmann::json probe = read_json_file(node_file);
                const std::string probe_ctx = path_to_utf8(node_file);
                const std::string node_id = require_string(probe, "id", probe_ctx);
                if (manifest_index_by_id.find(node_id) == manifest_index_by_id.end()) {
                    throw GraphError(
                        GraphErrorCode::DanglingReference,
                        probe_ctx + ": node id '" + node_id + "' is not registered in graph_edges.json");
                }
                if (!discovered_files_by_id.emplace(node_id, node_file).second) {
                    throw GraphError(
                        GraphErrorCode::DuplicateEntry,
                        probe_ctx + ": duplicate node JSON file for node id '" + node_id + "'");
                }
            }
        }
    }

    // 6. Build NodeDef for every manifest node (full JSON when present, manifest-backed otherwise)
    catalog.nodes.reserve(manifest_nodes.size());
    for (const auto& entry : manifest_nodes) {
        std::optional<std::filesystem::path> resolved_file;
        if (entry.file.has_value()) {
            resolved_file = resolve_safe_node_path(content_dir, *entry.file, manifest_ctx + ".nodes[" + entry.id + "]");
            std::error_code f_ec;
            if (!std::filesystem::exists(*resolved_file, f_ec) || !std::filesystem::is_regular_file(*resolved_file, f_ec)) {
                throw GraphError(
                    GraphErrorCode::IoError,
                    "Node file not found for '" + entry.id + "': " + path_to_utf8(*resolved_file));
            }
        } else {
            const auto disc_it = discovered_files_by_id.find(entry.id);
            if (disc_it != discovered_files_by_id.end()) {
                resolved_file = disc_it->second;
            }
        }

        if (resolved_file.has_value()) {
            ParsedNodeFile parsed = parse_node_file(*resolved_file, content_dir, entry.status);
            if (parsed.node.id != entry.id) {
                throw GraphError(
                    GraphErrorCode::ContentMismatch,
                    "Node file id '" + parsed.node.id + "' does not match graph_edges.json id '" + entry.id + "'");
            }
            if (parsed.node.subject != entry.subject) {
                throw GraphError(
                    GraphErrorCode::ContentMismatch,
                    "Node file subject '" + parsed.node.subject + "' for '" + entry.id +
                        "' does not match graph_edges.json subject '" + entry.subject + "'");
            }
            if (parsed.node.tier != entry.tier) {
                throw GraphError(
                    GraphErrorCode::ContentMismatch,
                    "Node file tier (" + std::to_string(parsed.node.tier) + ") for '" + entry.id +
                        "' does not match graph_edges.json tier (" + std::to_string(entry.tier) + ")");
            }

            const std::string file_ctx = path_to_utf8(*resolved_file);

            // Reconcile prerequisites (preserve existing non-empty relations from graph_edges.json)
            for (const auto& prereq_id : parsed.node.prerequisites) {
                EdgeDef edge;
                edge.from = prereq_id;
                edge.to = entry.id;
                edge.kind = EdgeKind::Prerequisite;
                edge.relation = "";
                upsert_edge(edge, /*reject_duplicate=*/false, file_ctx + ".prerequisites");
            }

            // Reconcile bridge_edges (preserve existing non-empty relations; fill empty ones)
            for (const auto& [target, relation] : parsed.bridge_edges) {
                EdgeDef edge;
                edge.from = entry.id;
                edge.to = target;
                edge.kind = EdgeKind::Bridge;
                edge.relation = relation;
                upsert_edge(edge, /*reject_duplicate=*/false, file_ctx + ".bridge_edges");
            }

            // Validate review_primer.linked_review_nodes references
            if (parsed.node.review_primer.has_value()) {
                for (const auto& linked : parsed.node.review_primer->linked_review_nodes) {
                    if (manifest_index_by_id.find(linked.node_id) == manifest_index_by_id.end()) {
                        throw GraphError(
                            GraphErrorCode::DanglingReference,
                            file_ctx + ".review_primer.linked_review_nodes: unknown node_id '" +
                                linked.node_id + "'");
                    }
                }
            }

            catalog.nodes.push_back(std::move(parsed.node));
        } else {
            // Manifest-backed planned node (Option A: 100% open-access enterable, has_full_content = false)
            NodeDef planned;
            planned.id = entry.id;
            planned.title = humanize_node_slug(entry.id);
            planned.subject = entry.subject;
            planned.tier = entry.tier;
            planned.status = entry.status;
            planned.has_full_content = false;
            planned.granularity = "atomic";
            planned.estimated_study_minutes = 10;
            planned.is_fundamental_theorem = false;
            catalog.nodes.push_back(std::move(planned));
        }
    }

    // 7. Synchronize each NodeDef::prerequisites from the unified prerequisite edges
    std::unordered_map<std::string, std::vector<std::string>> prereqs_by_node;
    for (const auto& edge : catalog.edges) {
        if (edge.kind == EdgeKind::Prerequisite) {
            prereqs_by_node[edge.to].push_back(edge.from);
        }
    }
    for (auto& node : catalog.nodes) {
        auto it = prereqs_by_node.find(node.id);
        if (it != prereqs_by_node.end()) {
            node.prerequisites = std::move(it->second);
        } else {
            node.prerequisites.clear();
        }
    }

    return catalog;
}

} // namespace silicon_mind::graph
