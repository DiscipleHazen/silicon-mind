#pragma once

#include "templates/template_types.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace silicon_mind::templates {

class TemplateLoader {
public:
    // Loads and validates all templates under <content_dir>/subjects/*/templates/*.json.
    // When valid_node_ids is provided, rejects any template whose node_id is not in that set.
    [[nodiscard]] static std::vector<TemplateDef> load_from_directory(
        const std::filesystem::path& content_dir,
        const std::unordered_set<std::string>* valid_node_ids = nullptr);

    // Loads and validates a single template file given a relative path inside content_dir.
    // Rejects absolute paths and path-traversal attempts escaping content_dir.
    [[nodiscard]] static TemplateDef load_relative_file(
        const std::filesystem::path& content_dir,
        std::string_view relative_file_path,
        const std::unordered_set<std::string>* valid_node_ids = nullptr);

    [[nodiscard]] static bool is_valid_template_id(std::string_view template_id);
    [[nodiscard]] static bool is_valid_node_id(std::string_view node_id);
};

} // namespace silicon_mind::templates
