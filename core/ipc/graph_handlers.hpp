#pragma once

#include "graph/complexity_graph.hpp"
#include "ipc/ipc_router.hpp"
#include "storage/profile_manager.hpp"

namespace silicon_mind::ipc {

void register_graph_handlers(
    IpcRouter& router,
    const graph::ComplexityGraph& graph,
    storage::ProfileManager& profile_manager);

} // namespace silicon_mind::ipc
