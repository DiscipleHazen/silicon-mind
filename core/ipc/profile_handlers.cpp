#include "ipc/profile_handlers.hpp"

#include "storage/profile_types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace silicon_mind::ipc {

namespace {

[[noreturn]] void rethrow_as_ipc_error(const storage::StorageError& ex) {
    using storage::StorageErrorCode;
    switch (ex.code()) {
        case StorageErrorCode::InvalidArgument:
            throw IpcError(kInvalidParams, ex.what());
        case StorageErrorCode::NotFound:
            throw IpcError(kProfileNotFound, ex.what());
        case StorageErrorCode::AlreadyExists:
            throw IpcError(kProfileAlreadyExists, ex.what());
        case StorageErrorCode::ResetConfirmationRequired:
            throw IpcError(kResetConfirmationRequired, ex.what());
        case StorageErrorCode::NoActiveProfile:
            throw IpcError(kNoActiveProfile, ex.what());
        case StorageErrorCode::DatabaseError:
            throw IpcError(kInternalError, ex.what());
    }
    throw IpcError(kInternalError, ex.what());
}

void require_object_params(const nlohmann::json& params) {
    if (!params.is_object()) {
        throw IpcError(kInvalidParams, "params must be a JSON object");
    }
}

std::optional<std::string> get_optional_string(const nlohmann::json& params, const char* key) {
    if (!params.contains(key) || params.at(key).is_null()) {
        return std::nullopt;
    }
    if (!params.at(key).is_string()) {
        throw IpcError(kInvalidParams, std::string("Parameter '") + key + "' must be a string");
    }
    return params.at(key).get<std::string>();
}

std::string get_required_string(const nlohmann::json& params, const char* key) {
    if (!params.contains(key) || !params.at(key).is_string()) {
        throw IpcError(kInvalidParams, std::string("Missing or non-string parameter '") + key + "'");
    }
    return params.at(key).get<std::string>();
}

} // namespace

void register_profile_handlers(IpcRouter& router, storage::ProfileManager& manager) {
    router.register_method("profile.list", [&manager](const nlohmann::json& params) -> nlohmann::json {
        require_object_params(params);
        try {
            const auto listed = manager.list_profiles();
            return nlohmann::json{
                {"active_profile_slug", listed.active_profile_slug.has_value()
                    ? nlohmann::json(*listed.active_profile_slug)
                    : nlohmann::json(nullptr)},
                {"profiles", listed.profiles},
            };
        } catch (const storage::StorageError& ex) {
            rethrow_as_ipc_error(ex);
        }
    });

    router.register_method("profile.create", [&manager](const nlohmann::json& params) -> nlohmann::json {
        require_object_params(params);

        storage::CreateProfileOptions options;
        options.display_name = get_required_string(params, "display_name");
        options.profile_slug = get_optional_string(params, "profile_slug");

        if (params.contains("desired_retention") && !params.at("desired_retention").is_null()) {
            if (!params.at("desired_retention").is_number()) {
                throw IpcError(kInvalidParams, "Parameter 'desired_retention' must be a number");
            }
            options.desired_retention = params.at("desired_retention").get<double>();
        }

        if (params.contains("select") && !params.at("select").is_null()) {
            if (!params.at("select").is_boolean()) {
                throw IpcError(kInvalidParams, "Parameter 'select' must be a boolean");
            }
            options.select = params.at("select").get<bool>();
        }

        try {
            const auto created = manager.create_profile(options);
            return nlohmann::json{
                {"profile", created.profile},
                {"selected", created.selected},
            };
        } catch (const storage::StorageError& ex) {
            rethrow_as_ipc_error(ex);
        }
    });

    router.register_method("profile.select", [&manager](const nlohmann::json& params) -> nlohmann::json {
        require_object_params(params);
        const std::string slug = get_required_string(params, "profile_slug");

        try {
            const auto summary = manager.select_profile(slug);
            return nlohmann::json{
                {"active_profile_slug", summary.meta.profile_slug},
                {"profile", summary},
            };
        } catch (const storage::StorageError& ex) {
            rethrow_as_ipc_error(ex);
        }
    });

    router.register_method("profile.export_json", [&manager](const nlohmann::json& params) -> nlohmann::json {
        require_object_params(params);
        const auto slug_opt = get_optional_string(params, "profile_slug");
        const std::optional<std::string_view> slug_view =
            slug_opt.has_value() ? std::optional<std::string_view>(*slug_opt) : std::nullopt;

        try {
            const auto exported = manager.export_profile(slug_view);
            return nlohmann::json(exported);
        } catch (const storage::StorageError& ex) {
            rethrow_as_ipc_error(ex);
        }
    });

    router.register_method("profile.reset", [&manager](const nlohmann::json& params) -> nlohmann::json {
        require_object_params(params);

        if (!params.contains("confirm_token") || !params.at("confirm_token").is_string() ||
            params.at("confirm_token").get<std::string_view>() != storage::kResetConfirmToken) {
            throw IpcError(
                kResetConfirmationRequired,
                "Reset rejected: confirm_token must be exactly \"RESET\"");
        }

        const std::string confirm_token = params.at("confirm_token").get<std::string>();
        const auto slug_opt = get_optional_string(params, "profile_slug");
        const std::optional<std::string_view> slug_view =
            slug_opt.has_value() ? std::optional<std::string_view>(*slug_opt) : std::nullopt;

        try {
            const auto reset_result = manager.reset_profile(confirm_token, slug_view);
            return nlohmann::json{
                {"reset", true},
                {"profile_slug", reset_result.profile_slug},
                {"cleared", reset_result.cleared},
            };
        } catch (const storage::StorageError& ex) {
            rethrow_as_ipc_error(ex);
        }
    });
}

} // namespace silicon_mind::ipc
