#pragma once

#include "graph/complexity_graph.hpp"
#include "ipc/ipc_router.hpp"
#include "storage/profile_manager.hpp"
#include "templates/template_engine.hpp"

namespace silicon_mind::ipc {

void register_exercise_handlers(
    IpcRouter& router,
    const templates::TemplateEngine& template_engine,
    const graph::ComplexityGraph& graph,
    storage::ProfileManager& profile_manager);

} // namespace silicon_mind::ipc
