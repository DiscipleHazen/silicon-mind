#pragma once

#include "templates/template_types.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace silicon_mind::templates {

class TemplateEngine {
public:
    [[nodiscard]] static TemplateEngine from_templates(std::vector<TemplateDef> templates);
    [[nodiscard]] static TemplateEngine load_from_directory(
        const std::filesystem::path& content_dir,
        const std::unordered_set<std::string>* valid_node_ids = nullptr);

    [[nodiscard]] std::size_t template_count() const noexcept { return templates_.size(); }
    [[nodiscard]] bool has_template(std::string_view template_id) const;
    [[nodiscard]] const TemplateDef& get_template(std::string_view template_id) const;
    [[nodiscard]] std::vector<std::string> template_ids_for_node(std::string_view node_id) const;

    // Deterministically instantiates a template with an explicit uint64_t seed.
    // Strictly redacts all answer keys, reveal steps, and solution explanations.
    [[nodiscard]] InstantiatedExercise instantiate(
        std::string_view template_id,
        std::uint64_t seed) const;

    // Stateless deterministic grading: re-instantiates (template_id, seed), evaluates `response`,
    // and returns full feedback, solution explanation, and hydrated SystemsLensSnapshot reveal steps.
    [[nodiscard]] GradeResult grade(
        std::string_view template_id,
        std::uint64_t seed,
        const nlohmann::json& response) const;

private:
    struct ResolvedInstance {
        ParamBindings parameters;
        nlohmann::json hydrated_payload;
        nlohmann::json redacted_payload;
        std::vector<std::string> parsons_scrambled_lines;
        std::string prompt_markdown;
        std::vector<std::string> hint_ladder;
        std::string solution_explanation_md;
        std::optional<nlohmann::json> initial_snapshot;
        std::vector<nlohmann::json> reveal_steps;
    };

    explicit TemplateEngine(std::vector<TemplateDef> templates);

    [[nodiscard]] ResolvedInstance resolve_instance(
        const TemplateDef& def,
        std::uint64_t seed) const;

    std::vector<TemplateDef> templates_;
    std::unordered_map<std::string, std::size_t> index_by_id_;
    std::unordered_map<std::string, std::vector<std::size_t>> indices_by_node_;
};

} // namespace silicon_mind::templates
