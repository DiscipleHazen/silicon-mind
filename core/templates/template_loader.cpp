#include "templates/template_loader.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <utility>

namespace silicon_mind::templates {

namespace {

constexpr std::array<std::string_view, 13> kAllowedTemplateKeys = {
    "template_id",
    "node_id",
    "intersection_tags",
    "mode",
    "estimated_seconds",
    "difficulty_base",
    "is_review_warmup_friendly",
    "parameters",
    "prompt_markdown",
    "payload",
    "systems_lens_binding",
    "hint_ladder",
    "solution_explanation_md",
};

constexpr std::array<std::string_view, 6> kValidVisualizers = {
    "memory_stack_grid",
    "bit_register_viewer",
    "cpu_pipeline_asm",
    "big_o_plotter",
    "graph_tree_canvas",
    "math_vector_plane",
};

constexpr std::array<std::string_view, 3> kValidLensModes = {
    "static_steps",
    "parametric_generator",
    "sandbox_live_trace",
};

template <std::size_t N>
bool contains_sv(const std::array<std::string_view, N>& values, std::string_view target) {
    return std::find(values.begin(), values.end(), target) != values.end();
}

std::string path_to_utf8(const std::filesystem::path& path) {
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

bool is_valid_ident_segment(std::string_view s) {
    if (s.empty()) {
        return false;
    }
    for (const char ch : s) {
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

std::filesystem::path resolve_safe_path(
    const std::filesystem::path& content_dir,
    std::string_view raw_rel_path) {
    if (raw_rel_path.empty()) {
        throw TemplateError(TemplateErrorCode::SchemaError, "Template file path must not be empty");
    }
    if (raw_rel_path.front() == '/' || raw_rel_path.front() == '\\' ||
        (raw_rel_path.size() >= 2 && raw_rel_path[1] == ':')) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            "Template file path must be relative: " + std::string(raw_rel_path));
    }

    std::string normalized(raw_rel_path);
    std::replace(normalized.begin(), normalized.end(), '\\', '/');

    std::filesystem::path rel_path(normalized);
    if (rel_path.is_absolute()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            "Template file path must be relative: " + normalized);
    }
    for (const auto& comp : rel_path) {
        if (comp == "..") {
            throw TemplateError(
                TemplateErrorCode::SchemaError,
                "Template file path must not contain '..': " + normalized);
        }
    }

    constexpr std::string_view kContentPrefix = "content/";
    if (normalized.rfind(kContentPrefix, 0) == 0) {
        rel_path = std::filesystem::path(normalized.substr(kContentPrefix.size()));
    }

    std::error_code ec;
    const auto canonical_root = std::filesystem::weakly_canonical(content_dir, ec);
    const auto candidate = std::filesystem::weakly_canonical(content_dir / rel_path, ec);
    if (ec || !is_path_within(candidate, canonical_root)) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            "Template file path escapes content directory: " + normalized);
    }
    return candidate;
}

nlohmann::json read_json_file(const std::filesystem::path& file_path) {
    std::ifstream in(file_path, std::ios::binary);
    if (!in.is_open()) {
        throw TemplateError(
            TemplateErrorCode::IoError,
            "Failed to open template JSON file: " + path_to_utf8(file_path));
    }

    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        throw TemplateError(
            TemplateErrorCode::IoError,
            "Failed to read template JSON file: " + path_to_utf8(file_path));
    }

    try {
        return nlohmann::json::parse(buffer.str());
    } catch (const nlohmann::json::parse_error& ex) {
        throw TemplateError(
            TemplateErrorCode::ParseError,
            "JSON parse error in " + path_to_utf8(file_path) + ": " + ex.what());
    }
}

const nlohmann::json& require_field(
    const nlohmann::json& obj,
    std::string_view key,
    std::string_view context) {
    const std::string key_str(key);
    if (!obj.is_object() || !obj.contains(key_str)) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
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
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be a string");
    }
    std::string str = val.get<std::string>();
    if (str.size() < min_length) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' is shorter than minimum length");
    }
    return str;
}

int require_int(const nlohmann::json& obj, std::string_view key, std::string_view context) {
    const auto& val = require_field(obj, key, context);
    if (val.is_boolean() || !val.is_number_integer()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be an integer");
    }
    return val.get<int>();
}

double require_number(const nlohmann::json& obj, std::string_view key, std::string_view context) {
    const auto& val = require_field(obj, key, context);
    if (val.is_boolean() || !val.is_number()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be a number");
    }
    const double d = val.get<double>();
    if (!std::isfinite(d)) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be finite");
    }
    return d;
}

const nlohmann::json& require_object(
    const nlohmann::json& obj,
    std::string_view key,
    std::string_view context) {
    const auto& val = require_field(obj, key, context);
    if (!val.is_object()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be an object");
    }
    return val;
}

const nlohmann::json& require_array(
    const nlohmann::json& obj,
    std::string_view key,
    std::string_view context) {
    const auto& val = require_field(obj, key, context);
    if (!val.is_array()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": field '" + std::string(key) + "' must be an array");
    }
    return val;
}

void validate_systems_lens_snapshot(const nlohmann::json& snap, std::string_view context) {
    if (!snap.is_object()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": snapshot must be a JSON object");
    }
    const std::string visualizer = require_string(snap, "visualizer", context);
    if (!contains_sv(kValidVisualizers, visualizer)) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": unknown snapshot visualizer '" + visualizer + "'");
    }
    (void)require_string(snap, "title", context, 0);
    const int step_index = require_int(snap, "step_index", context);
    const int total_steps = require_int(snap, "total_steps", context);
    if (step_index < 0) {
        throw TemplateError(TemplateErrorCode::SchemaError, std::string(context) + ": step_index must be >= 0");
    }
    if (total_steps < 1) {
        throw TemplateError(TemplateErrorCode::SchemaError, std::string(context) + ": total_steps must be >= 1");
    }
    const auto& big_o = require_object(snap, "big_o", context);
    (void)require_string(big_o, "time", std::string(context) + ".big_o", 0);
    (void)require_string(big_o, "space", std::string(context) + ".big_o", 0);
    (void)require_string(snap, "annotation", context, 3);
}

ParamSpec parse_param_spec(const nlohmann::json& spec_json, std::string_view context) {
    if (!spec_json.is_object()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": parameter spec must be a JSON object");
    }

    const std::string type_str = require_string(spec_json, "type", context);
    const auto type_opt = param_type_from_string(type_str);
    if (!type_opt.has_value()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            std::string(context) + ": unknown parameter type '" + type_str + "'");
    }

    ParamSpec spec;
    spec.type = *type_opt;

    switch (spec.type) {
        case ParamType::Int:
        case ParamType::Float: {
            const double min_v = require_number(spec_json, "min", context);
            const double max_v = require_number(spec_json, "max", context);
            if (min_v > max_v) {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    std::string(context) + ": parameter 'min' must be <= 'max'");
            }
            if (spec.type == ParamType::Int) {
                if (std::floor(min_v) != min_v || std::floor(max_v) != max_v) {
                    throw TemplateError(
                        TemplateErrorCode::SchemaError,
                        std::string(context) + ": int parameter 'min' and 'max' must be whole integers");
                }
            }
            spec.min_value = min_v;
            spec.max_value = max_v;

            if (spec_json.contains("step") && !spec_json.at("step").is_null()) {
                const double step_v = require_number(spec_json, "step", context);
                if (step_v <= 0.0) {
                    throw TemplateError(
                        TemplateErrorCode::SchemaError,
                        std::string(context) + ": parameter 'step' must be > 0");
                }
                if (spec.type == ParamType::Int && std::floor(step_v) != step_v) {
                    throw TemplateError(
                        TemplateErrorCode::SchemaError,
                        std::string(context) + ": int parameter 'step' must be a whole integer");
                }
                spec.step = step_v;
            }
            break;
        }
        case ParamType::Choice: {
            const auto& choices = require_array(spec_json, "choices", context);
            if (choices.empty()) {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    std::string(context) + ": choice parameter must have at least one option");
            }
            for (const auto& item : choices) {
                spec.choices.push_back(item);
            }
            break;
        }
        case ParamType::Expr: {
            spec.formula = require_string(spec_json, "formula", context, 1);
            break;
        }
    }

    return spec;
}

TemplateDef parse_template_file(
    const std::filesystem::path& file_path,
    const std::filesystem::path& content_dir,
    const std::unordered_set<std::string>* valid_node_ids) {
    const std::string context = path_to_utf8(file_path);
    const nlohmann::json doc = read_json_file(file_path);
    if (!doc.is_object()) {
        throw TemplateError(TemplateErrorCode::SchemaError, context + ": root must be a JSON object");
    }

    // Enforce template.schema.json additionalProperties: false at top level
    for (const auto& [key, _] : doc.items()) {
        if (!contains_sv(kAllowedTemplateKeys, key)) {
            throw TemplateError(
                TemplateErrorCode::SchemaError,
                context + ": unexpected top-level property '" + key + "'");
        }
    }

    TemplateDef def;
    def.template_id = require_string(doc, "template_id", context);
    if (!TemplateLoader::is_valid_template_id(def.template_id)) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            context + ": invalid template_id '" + def.template_id + "' (expected ^tpl_[a-z0-9_]+$)");
    }

    def.node_id = require_string(doc, "node_id", context);
    if (!TemplateLoader::is_valid_node_id(def.node_id)) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            context + ": invalid node_id '" + def.node_id + "'");
    }
    if (valid_node_ids != nullptr && valid_node_ids->find(def.node_id) == valid_node_ids->end()) {
        throw TemplateError(
            TemplateErrorCode::DanglingNodeReference,
            context + ": template '" + def.template_id + "' references unknown node_id '" + def.node_id + "'");
    }

    const auto& tags = require_array(doc, "intersection_tags", context);
    if (tags.empty()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            context + ": intersection_tags must contain at least 1 tag");
    }
    for (const auto& tag : tags) {
        if (!tag.is_string() || tag.get<std::string>().empty()) {
            throw TemplateError(
                TemplateErrorCode::SchemaError,
                context + ": intersection_tags items must be non-empty strings");
        }
        def.intersection_tags.push_back(tag.get<std::string>());
    }

    const std::string mode_str = require_string(doc, "mode", context);
    const auto mode_opt = question_mode_from_string(mode_str);
    if (!mode_opt.has_value()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            context + ": unknown question mode '" + mode_str + "'");
    }
    def.mode = *mode_opt;

    def.estimated_seconds = require_int(doc, "estimated_seconds", context);
    if (def.estimated_seconds < kMinEstimatedSeconds || def.estimated_seconds > kMaxEstimatedSeconds) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            context + ": estimated_seconds must be in [15, 900]");
    }

    def.difficulty_base = require_number(doc, "difficulty_base", context);
    if (def.difficulty_base < kMinDifficultyBase || def.difficulty_base > kMaxDifficultyBase) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            context + ": difficulty_base must be in [1.0, 10.0]");
    }

    if (doc.contains("is_review_warmup_friendly") && !doc.at("is_review_warmup_friendly").is_null()) {
        if (!doc.at("is_review_warmup_friendly").is_boolean()) {
            throw TemplateError(
                TemplateErrorCode::SchemaError,
                context + ": is_review_warmup_friendly must be a boolean");
        }
        def.is_review_warmup_friendly = doc.at("is_review_warmup_friendly").get<bool>();
    }

    const auto& params = require_object(doc, "parameters", context);
    for (const auto& [param_name, param_json] : params.items()) {
        if (!is_valid_ident_segment(param_name)) {
            throw TemplateError(
                TemplateErrorCode::SchemaError,
                context + ".parameters: invalid parameter name '" + param_name + "'");
        }
        def.parameters.emplace(
            param_name,
            parse_param_spec(param_json, context + ".parameters." + param_name));
    }

    def.prompt_markdown = require_string(doc, "prompt_markdown", context, 10);
    def.payload = require_object(doc, "payload", context);

    // systems_lens_binding
    const auto& binding_json = require_object(doc, "systems_lens_binding", context);
    const std::string binding_ctx = context + ".systems_lens_binding";
    def.systems_lens_binding.visualizer = require_string(binding_json, "visualizer", binding_ctx);
    if (!contains_sv(kValidVisualizers, def.systems_lens_binding.visualizer)) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            binding_ctx + ": unknown visualizer '" + def.systems_lens_binding.visualizer + "'");
    }
    def.systems_lens_binding.mode = require_string(binding_json, "mode", binding_ctx);
    if (!contains_sv(kValidLensModes, def.systems_lens_binding.mode)) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            binding_ctx + ": unknown mode '" + def.systems_lens_binding.mode + "'");
    }

    if (binding_json.contains("watch_variables") && !binding_json.at("watch_variables").is_null()) {
        const auto& watch = require_array(binding_json, "watch_variables", binding_ctx);
        for (const auto& w : watch) {
            if (!w.is_string()) {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    binding_ctx + ".watch_variables items must be strings");
            }
            def.systems_lens_binding.watch_variables.push_back(w.get<std::string>());
        }
    }

    if (binding_json.contains("highlight_overflow") && !binding_json.at("highlight_overflow").is_null()) {
        if (!binding_json.at("highlight_overflow").is_boolean()) {
            throw TemplateError(
                TemplateErrorCode::SchemaError,
                binding_ctx + ": highlight_overflow must be a boolean");
        }
        def.systems_lens_binding.highlight_overflow = binding_json.at("highlight_overflow").get<bool>();
    }

    if (binding_json.contains("initial_snapshot") && !binding_json.at("initial_snapshot").is_null()) {
        validate_systems_lens_snapshot(binding_json.at("initial_snapshot"), binding_ctx + ".initial_snapshot");
        def.systems_lens_binding.initial_snapshot = binding_json.at("initial_snapshot");
    }

    if (binding_json.contains("reveal_steps") && !binding_json.at("reveal_steps").is_null()) {
        const auto& steps = require_array(binding_json, "reveal_steps", binding_ctx);
        for (std::size_t i = 0; i < steps.size(); ++i) {
            validate_systems_lens_snapshot(
                steps[i],
                binding_ctx + ".reveal_steps[" + std::to_string(i) + "]");
            def.systems_lens_binding.reveal_steps.push_back(steps[i]);
        }
    }

    // hint_ladder
    const auto& hints = require_array(doc, "hint_ladder", context);
    if (hints.empty()) {
        throw TemplateError(
            TemplateErrorCode::SchemaError,
            context + ": hint_ladder must contain at least 1 hint");
    }
    for (const auto& h : hints) {
        if (!h.is_string() || h.get<std::string>().size() < 5) {
            throw TemplateError(
                TemplateErrorCode::SchemaError,
                context + ": each hint_ladder item must be a string of length >= 5");
        }
        def.hint_ladder.push_back(h.get<std::string>());
    }

    def.solution_explanation_md = require_string(doc, "solution_explanation_md", context, 10);

    std::error_code ec;
    const auto rel = std::filesystem::relative(file_path, content_dir, ec);
    if (!ec) {
        std::string rel_str = path_to_utf8(rel);
        std::replace(rel_str.begin(), rel_str.end(), '\\', '/');
        def.file_rel_path = "content/" + rel_str;
    }

    return def;
}

} // namespace

bool TemplateLoader::is_valid_template_id(std::string_view template_id) {
    constexpr std::string_view kPrefix = "tpl_";
    if (template_id.size() <= kPrefix.size() || template_id.substr(0, kPrefix.size()) != kPrefix) {
        return false;
    }
    return is_valid_ident_segment(template_id.substr(kPrefix.size()));
}

bool TemplateLoader::is_valid_node_id(std::string_view node_id) {
    const std::size_t dot = node_id.find('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 >= node_id.size()) {
        return false;
    }
    if (node_id.find('.', dot + 1) != std::string_view::npos) {
        return false;
    }
    return is_valid_ident_segment(node_id.substr(0, dot)) &&
           is_valid_ident_segment(node_id.substr(dot + 1));
}

TemplateDef TemplateLoader::load_relative_file(
    const std::filesystem::path& content_dir,
    std::string_view relative_file_path,
    const std::unordered_set<std::string>* valid_node_ids) {
    std::error_code ec;
    if (!std::filesystem::exists(content_dir, ec) || !std::filesystem::is_directory(content_dir, ec)) {
        throw TemplateError(
            TemplateErrorCode::IoError,
            "Content directory does not exist: " + path_to_utf8(content_dir));
    }

    const std::filesystem::path resolved = resolve_safe_path(content_dir, relative_file_path);
    if (!std::filesystem::exists(resolved, ec) || !std::filesystem::is_regular_file(resolved, ec)) {
        throw TemplateError(
            TemplateErrorCode::IoError,
            "Template file not found: " + path_to_utf8(resolved));
    }
    return parse_template_file(resolved, content_dir, valid_node_ids);
}

std::vector<TemplateDef> TemplateLoader::load_from_directory(
    const std::filesystem::path& content_dir,
    const std::unordered_set<std::string>* valid_node_ids) {
    std::error_code ec;
    if (!std::filesystem::exists(content_dir, ec) || !std::filesystem::is_directory(content_dir, ec)) {
        throw TemplateError(
            TemplateErrorCode::IoError,
            "Content directory does not exist: " + path_to_utf8(content_dir));
    }

    const std::filesystem::path subjects_dir = content_dir / "subjects";
    std::vector<TemplateDef> templates;
    if (!std::filesystem::exists(subjects_dir, ec) || !std::filesystem::is_directory(subjects_dir, ec)) {
        return templates;
    }

    std::vector<std::filesystem::path> subject_dirs;
    for (const auto& entry : std::filesystem::directory_iterator(subjects_dir, ec)) {
        if (ec) {
            break;
        }
        std::error_code is_dir_ec;
        if (entry.is_directory(is_dir_ec) && !is_dir_ec) {
            subject_dirs.push_back(entry.path());
        }
    }
    std::sort(subject_dirs.begin(), subject_dirs.end());

    const auto canonical_root = std::filesystem::weakly_canonical(content_dir, ec);
    std::unordered_set<std::string> seen_ids;

    for (const auto& subj_dir : subject_dirs) {
        const std::filesystem::path templates_dir = subj_dir / "templates";
        std::error_code td_ec;
        if (!std::filesystem::exists(templates_dir, td_ec) ||
            !std::filesystem::is_directory(templates_dir, td_ec)) {
            continue;
        }

        std::vector<std::filesystem::path> files;
        for (const auto& f_entry : std::filesystem::directory_iterator(templates_dir, td_ec)) {
            if (td_ec) {
                break;
            }
            std::error_code f_ec;
            if (f_entry.is_regular_file(f_ec) && !f_ec &&
                path_to_utf8(f_entry.path().extension()) == ".json") {
                files.push_back(f_entry.path());
            }
        }
        std::sort(files.begin(), files.end());

        for (const auto& tpl_file : files) {
            std::error_code can_ec;
            const auto canonical_file = std::filesystem::weakly_canonical(tpl_file, can_ec);
            if (can_ec || !is_path_within(canonical_file, canonical_root)) {
                throw TemplateError(
                    TemplateErrorCode::SchemaError,
                    "Template file escapes content directory: " + path_to_utf8(tpl_file));
            }

            TemplateDef def = parse_template_file(canonical_file, content_dir, valid_node_ids);
            if (!seen_ids.insert(def.template_id).second) {
                throw TemplateError(
                    TemplateErrorCode::DuplicateTemplate,
                    "Duplicate template_id '" + def.template_id + "' found in " + path_to_utf8(tpl_file));
            }
            templates.push_back(std::move(def));
        }
    }

    return templates;
}

} // namespace silicon_mind::templates
