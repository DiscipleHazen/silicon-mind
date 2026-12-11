#pragma once

#include "graph/graph_types.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace silicon_mind::graph {

class ContentLoader {
public:
    // Loads and validates <content_dir>/graph_edges.json plus all associated node JSON files
    // under <content_dir>/subjects/*/nodes/*.json.
    // Throws GraphError on I/O, JSON parse, schema, duplicate, path-traversal, mismatch,
    // self-loop, or dangling-reference errors.
    [[nodiscard]] static GraphCatalog load_from_directory(const std::filesystem::path& content_dir);

    [[nodiscard]] static bool is_valid_node_id(std::string_view node_id);
    [[nodiscard]] static bool is_valid_identifier(std::string_view id);
    [[nodiscard]] static std::string humanize_node_slug(std::string_view node_id);
};

} // namespace silicon_mind::graph
