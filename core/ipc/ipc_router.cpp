#include "ipc/ipc_router.hpp"

#include <exception>
#include <utility>

namespace silicon_mind::ipc {

namespace {

nlohmann::json make_error_response(const nlohmann::json& id, int code, std::string message) {
    return nlohmann::json{
        {"jsonrpc", "2.0"},
        {"id", id},
        {"error", {{"code", code}, {"message", std::move(message)}}},
    };
}

} // namespace

void IpcRouter::register_method(std::string method, Handler handler) {
    handlers_.insert_or_assign(std::move(method), std::move(handler));
}

bool IpcRouter::has_method(std::string_view method) const {
    return handlers_.find(std::string(method)) != handlers_.end();
}

nlohmann::json IpcRouter::dispatch_json(const nlohmann::json& request) const {
    if (!request.is_object()) {
        return make_error_response(nullptr, kInvalidRequest, "Request must be a JSON object");
    }

    const nlohmann::json id = request.contains("id") ? request.at("id") : nlohmann::json(nullptr);

    if (!request.contains("jsonrpc") || !request.at("jsonrpc").is_string() ||
        request.at("jsonrpc").get<std::string_view>() != "2.0") {
        return make_error_response(id, kInvalidRequest, "Missing or invalid jsonrpc version (expected \"2.0\")");
    }

    if (!request.contains("method") || !request.at("method").is_string()) {
        return make_error_response(id, kInvalidRequest, "Missing or non-string method");
    }

    const std::string method = request.at("method").get<std::string>();
    if (method.empty()) {
        return make_error_response(id, kInvalidRequest, "Method name must not be empty");
    }

    const auto it = handlers_.find(method);
    if (it == handlers_.end()) {
        return make_error_response(id, kMethodNotFound, "Method not found: " + method);
    }

    const nlohmann::json params =
        request.contains("params") ? request.at("params") : nlohmann::json::object();

    try {
        nlohmann::json result = it->second(params);
        return nlohmann::json{
            {"jsonrpc", "2.0"},
            {"id", id},
            {"result", std::move(result)},
        };
    } catch (const IpcError& ex) {
        return make_error_response(id, ex.code(), ex.what());
    } catch (const std::exception& ex) {
        return make_error_response(id, kInternalError, ex.what());
    } catch (...) {
        return make_error_response(id, kInternalError, "Unknown internal error");
    }
}

std::string IpcRouter::dispatch(std::string_view raw_request) const {
    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(raw_request);
    } catch (const nlohmann::json::parse_error& ex) {
        return make_error_response(nullptr, kParseError, std::string("Parse error: ") + ex.what()).dump();
    }
    return dispatch_json(parsed).dump();
}

} // namespace silicon_mind::ipc
