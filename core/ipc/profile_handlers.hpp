#pragma once

#include "ipc/ipc_router.hpp"
#include "storage/profile_manager.hpp"

namespace silicon_mind::ipc {

void register_profile_handlers(IpcRouter& router, storage::ProfileManager& manager);

} // namespace silicon_mind::ipc
