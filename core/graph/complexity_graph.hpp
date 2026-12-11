#pragma once

#include "graph/graph_types.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace silicon_mind::graph {

class ComplexityGraph {
public:
    [[nodiscard]] static ComplexityGraph from_catalog(GraphCatalog catalog);
    [[nodiscard]] static ComplexityGraph load_from_directory(const std::filesystem::path& content_dir);

    [[nodiscard]] const GraphCatalog& catalog() const noexcept { return catalog_; }
    [[nodiscard]] std::size_t node_count() const noexcept { return catalog_.nodes.size(); }
    [[nodiscard]] std::size_t edge_count() const noexcept { return catalog_.edges.size(); }
    [[nodiscard]] const std::vector<std::string>& topological_order() const noexcept { return topo_order_; }

    [[nodiscard]] bool has_node(std::string_view node_id) const;
    [[nodiscard]] const NodeDef& get_node(std::string_view node_id) const;

    [[nodiscard]] std::vector<std::string> prerequisites_of(std::string_view node_id) const;
    [[nodiscard]] std::vector<std::string> dependents_of(std::string_view node_id) const;
    [[nodiscard]] std::vector<EdgeDef> outgoing_bridges(std::string_view node_id) const;
    [[nodiscard]] std::vector<EdgeDef> incoming_bridges(std::string_view node_id) const;

    // Pure open-access evaluation against a detached ProgressSnapshot (zero SQLite dependency).
    [[nodiscard]] MapState evaluate_map_state(const ProgressSnapshot& snapshot) const;
    [[nodiscard]] NodeDetail evaluate_node_detail(
        std::string_view node_id,
        const ProgressSnapshot& snapshot) const;

private:
    struct NodeCardAggregate {
        int card_count = 0;
        int due_card_count = 0;
        std::optional<std::int64_t> next_due_at_ms;
        std::optional<double> min_due_retrievability;
        std::optional<double> min_any_retrievability;
    };

    explicit ComplexityGraph(GraphCatalog catalog);

    void validate_and_index();
    void verify_acyclic_and_sort();
    [[nodiscard]] std::size_t require_node_index(std::string_view node_id) const;

    [[nodiscard]] std::vector<double> build_mastery_vector(const ProgressSnapshot& snapshot) const;
    [[nodiscard]] std::vector<NodeCardAggregate> aggregate_cards(const ProgressSnapshot& snapshot) const;
    [[nodiscard]] EvaluatedEdge evaluate_edge(
        const EdgeDef& edge,
        const std::vector<double>& masteries) const;

    GraphCatalog catalog_;
    std::unordered_map<std::string, std::size_t> node_index_by_id_;
    std::unordered_map<std::string, std::size_t> subject_index_by_id_;
    std::unordered_map<int, std::size_t> tier_index_by_num_;

    std::vector<std::vector<std::size_t>> prereq_indices_;
    std::vector<std::vector<std::size_t>> dependent_indices_;
    std::vector<std::vector<std::size_t>> prereq_edge_indices_in_;
    std::vector<std::vector<std::size_t>> prereq_edge_indices_out_;
    std::vector<std::vector<std::size_t>> bridge_edge_indices_out_;
    std::vector<std::vector<std::size_t>> bridge_edge_indices_in_;

    std::vector<std::string> topo_order_;
    std::vector<std::size_t> topo_rank_by_node_;
};

} // namespace silicon_mind::graph
