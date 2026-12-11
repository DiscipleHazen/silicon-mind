#pragma once

#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>

#include <nlohmann/json.hpp>

namespace silicon_mind::ipc {

inline constexpr int kParseError = -32700;
inline constexpr int kInvalidRequest = -32600;
inline constexpr int kMethodNotFound = -32601;
inline constexpr int kInvalidParams = -32602;
inline constexpr int kInternalError = -32603;

// Domain-specific JSON-RPC server error codes (-32000..-32099)
inline constexpr int kProfileNotFound = -32001;
inline constexpr int kProfileAlreadyExists = -32002;
inline constexpr int kResetConfirmationRequired = -32003;
inline constexpr int kNoActiveProfile = -32004;
inline constexpr int kNodeNotFound = -32005;
inline constexpr int kGraphLoadError = -32006;
inline constexpr int kTemplateNotFound = -32007;
inline constexpr int kSandboxNotAvailable = -32008;

class IpcError : public std::runtime_error {
public:
    IpcError(int code, const std::string& message)
        : std::runtime_error(message), code_(code) {}

    [[nodiscard]] int code() const noexcept { return code_; }

private:
    int code_;
};

using Handler = std::function<nlohmann::json(const nlohmann::json& params)>;

class IpcRouter {
public:
    void register_method(std::string method, Handler handler);
    [[nodiscard]] bool has_method(std::string_view method) const;

    [[nodiscard]] nlohmann::json dispatch_json(const nlohmann::json& request) const;
    [[nodiscard]] std::string dispatch(std::string_view raw_request) const;

private:
    std::unordered_map<std::string, Handler> handlers_;
};

} // namespace silicon_mind::ipc
