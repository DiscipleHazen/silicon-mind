#include "app/local_asset_server.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string_view>
#include <vector>

namespace silicon_mind::app {

namespace {

#ifdef _WIN32
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidNativeSocket = INVALID_SOCKET;

void close_native_socket(NativeSocket sock) noexcept {
    if (sock != INVALID_SOCKET) {
        ::closesocket(sock);
    }
}

void shutdown_write(NativeSocket sock) noexcept {
    ::shutdown(sock, SD_SEND);
}

void set_socket_timeouts(NativeSocket sock) noexcept {
    const DWORD timeout_ms = 2000;
    ::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
    ::setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
}
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidNativeSocket = -1;

void close_native_socket(NativeSocket sock) noexcept {
    if (sock >= 0) {
        ::close(sock);
    }
}

void shutdown_write(NativeSocket sock) noexcept {
    ::shutdown(sock, SHUT_WR);
}

void set_socket_timeouts(NativeSocket sock) noexcept {
    struct timeval tv{};
    tv.tv_sec = 2;
    tv.tv_usec = 0;
    ::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}
#endif

class WinsockGuard {
public:
    WinsockGuard() noexcept {
#ifdef _WIN32
        WSADATA wsa_data{};
        initialized_ = (::WSAStartup(MAKEWORD(2, 2), &wsa_data) == 0);
#else
        initialized_ = true;
#endif
    }

    ~WinsockGuard() noexcept {
#ifdef _WIN32
        if (initialized_) {
            ::WSACleanup();
        }
#endif
    }

    WinsockGuard(const WinsockGuard&) = delete;
    WinsockGuard& operator=(const WinsockGuard&) = delete;

    [[nodiscard]] bool ok() const noexcept { return initialized_; }

private:
    bool initialized_{false};
};

class ScopedSocket {
public:
    explicit ScopedSocket(NativeSocket sock) noexcept : sock_(sock) {}
    ~ScopedSocket() noexcept { close_native_socket(sock_); }

    ScopedSocket(const ScopedSocket&) = delete;
    ScopedSocket& operator=(const ScopedSocket&) = delete;

    [[nodiscard]] NativeSocket get() const noexcept { return sock_; }

private:
    NativeSocket sock_;
};

std::string url_decode(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '%' && i + 2 < input.size() &&
            std::isxdigit(static_cast<unsigned char>(input[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(input[i + 2]))) {
            auto hex_val = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
                return 10 + (c - 'A');
            };
            const int decoded = (hex_val(input[i + 1]) << 4) | hex_val(input[i + 2]);
            out.push_back(static_cast<char>(decoded));
            i += 2;
        } else {
            out.push_back(input[i]);
        }
    }
    return out;
}

std::string_view mime_type_for(const std::filesystem::path& file_path) {
    std::string ext = file_path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".js" || ext == ".mjs") return "application/javascript; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".ico") return "image/x-icon";
    if (ext == ".woff2") return "font/woff2";
    if (ext == ".woff") return "font/woff";
    if (ext == ".ttf") return "font/ttf";
    if (ext == ".wasm") return "application/wasm";
    if (ext == ".txt" || ext == ".map") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

bool send_all(NativeSocket sock, const char* data, std::size_t size) noexcept {
    std::size_t sent_total = 0;
    while (sent_total < size) {
        const std::size_t chunk = std::min<std::size_t>(size - sent_total, 65536);
#ifdef _WIN32
        const int n = ::send(sock, data + sent_total, static_cast<int>(chunk), 0);
#else
        const ssize_t n = ::send(sock, data + sent_total, chunk, 0);
#endif
        if (n <= 0) {
            return false;
        }
        sent_total += static_cast<std::size_t>(n);
    }
    return true;
}

void send_http_response(
    NativeSocket sock,
    int status_code,
    std::string_view status_text,
    std::string_view content_type,
    std::string_view body,
    bool head_only = false) {
    std::ostringstream header;
    header << "HTTP/1.1 " << status_code << ' ' << status_text << "\r\n"
           << "Content-Type: " << content_type << "\r\n"
           << "Content-Length: " << body.size() << "\r\n"
           << "Cache-Control: no-cache\r\n"
           << "X-Content-Type-Options: nosniff\r\n"
           << "Connection: close\r\n\r\n";

    const std::string header_str = header.str();
    if (!send_all(sock, header_str.data(), header_str.size())) {
        return;
    }
    if (!head_only && !body.empty()) {
        (void)send_all(sock, body.data(), body.size());
    }
}

bool is_within_root(const std::filesystem::path& canonical_root, const std::filesystem::path& candidate) {
    auto root_it = canonical_root.begin();
    auto cand_it = candidate.begin();
    for (; root_it != canonical_root.end(); ++root_it, ++cand_it) {
        if (cand_it == candidate.end() || *root_it != *cand_it) {
            return false;
        }
    }
    return true;
}

} // namespace

struct LocalAssetServer::Impl {
    WinsockGuard winsock;
    NativeSocket listen_socket{kInvalidNativeSocket};
    std::filesystem::path canonical_root;
};

LocalAssetServer::LocalAssetServer(std::filesystem::path root_dir)
    : root_dir_(std::move(root_dir)), impl_(std::make_unique<Impl>()) {}

LocalAssetServer::~LocalAssetServer() {
    stop();
}

bool LocalAssetServer::start() {
    if (running_.load()) {
        return true;
    }

    if (!impl_->winsock.ok()) {
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::exists(root_dir_, ec) || !std::filesystem::is_directory(root_dir_, ec)) {
        return false;
    }

    impl_->canonical_root = std::filesystem::weakly_canonical(root_dir_, ec);
    if (ec) {
        return false;
    }

    NativeSocket sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == kInvalidNativeSocket) {
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
    addr.sin_port = 0; // Ephemeral loopback port

    if (::bind(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        close_native_socket(sock);
        return false;
    }

    if (::listen(sock, 64) != 0) {
        close_native_socket(sock);
        return false;
    }

    sockaddr_in bound_addr{};
#ifdef _WIN32
    int addr_len = sizeof(bound_addr);
#else
    socklen_t addr_len = sizeof(bound_addr);
#endif
    if (::getsockname(sock, reinterpret_cast<sockaddr*>(&bound_addr), &addr_len) != 0) {
        close_native_socket(sock);
        return false;
    }

    impl_->listen_socket = sock;
    port_ = ::ntohs(bound_addr.sin_port);
    running_.store(true);

    accept_thread_ = std::thread([this]() { accept_loop(); });
    return true;
}

void LocalAssetServer::stop() {
    if (!running_.exchange(false)) {
        return;
    }

    const NativeSocket sock = impl_->listen_socket;
    impl_->listen_socket = kInvalidNativeSocket;
    close_native_socket(sock);

    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }

    std::unique_lock<std::mutex> lock(client_mutex_);
    client_cv_.wait(lock, [this]() { return active_clients_ == 0; });
}

std::string LocalAssetServer::url() const {
    return "http://127.0.0.1:" + std::to_string(port_) + "/";
}

void LocalAssetServer::accept_loop() {
    while (running_.load()) {
        const NativeSocket listen_sock = impl_->listen_socket;
        if (listen_sock == kInvalidNativeSocket) {
            break;
        }

        NativeSocket client = ::accept(listen_sock, nullptr, nullptr);
        if (client == kInvalidNativeSocket) {
            if (!running_.load()) {
                break;
            }
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(client_mutex_);
            ++active_clients_;
        }

        std::thread([this, client_handle = static_cast<std::uintptr_t>(client)]() {
            handle_client(client_handle);
            {
                std::lock_guard<std::mutex> lock(client_mutex_);
                if (active_clients_ > 0) {
                    --active_clients_;
                }
            }
            client_cv_.notify_all();
        }).detach();
    }
}

void LocalAssetServer::handle_client(std::uintptr_t client_socket) {
    ScopedSocket client(static_cast<NativeSocket>(client_socket));
    set_socket_timeouts(client.get());

    std::string request;
    request.reserve(1024);
    std::array<char, 2048> buf{};

    while (request.find("\r\n\r\n") == std::string::npos && request.size() < 16384) {
#ifdef _WIN32
        const int n = ::recv(client.get(), buf.data(), static_cast<int>(buf.size()), 0);
#else
        const ssize_t n = ::recv(client.get(), buf.data(), buf.size(), 0);
#endif
        if (n <= 0) {
            break;
        }
        request.append(buf.data(), static_cast<std::size_t>(n));
    }

    if (request.empty()) {
        return;
    }

    const std::size_t line_end = request.find("\r\n");
    const std::string_view request_line =
        line_end == std::string::npos ? std::string_view(request)
                                      : std::string_view(request).substr(0, line_end);

    const std::size_t sp1 = request_line.find(' ');
    const std::size_t sp2 = sp1 == std::string_view::npos ? std::string_view::npos : request_line.find(' ', sp1 + 1);
    if (sp1 == std::string_view::npos || sp2 == std::string_view::npos) {
        send_http_response(client.get(), 400, "Bad Request", "text/plain; charset=utf-8", "Bad Request");
        shutdown_write(client.get());
        return;
    }

    const std::string_view method = request_line.substr(0, sp1);
    if (method != "GET" && method != "HEAD") {
        send_http_response(client.get(), 405, "Method Not Allowed", "text/plain; charset=utf-8", "Method Not Allowed");
        shutdown_write(client.get());
        return;
    }
    const bool head_only = (method == "HEAD");

    std::string_view raw_target = request_line.substr(sp1 + 1, sp2 - sp1 - 1);
    if (const std::size_t qpos = raw_target.find('?'); qpos != std::string_view::npos) {
        raw_target = raw_target.substr(0, qpos);
    }
    if (const std::size_t hpos = raw_target.find('#'); hpos != std::string_view::npos) {
        raw_target = raw_target.substr(0, hpos);
    }

    std::string decoded = url_decode(raw_target);
    if (decoded.empty() || decoded == "/") {
        decoded = "/index.html";
    }
    while (!decoded.empty() && (decoded.front() == '/' || decoded.front() == '\\')) {
        decoded.erase(decoded.begin());
    }

    std::error_code ec;
    std::filesystem::path target_path = std::filesystem::weakly_canonical(impl_->canonical_root / decoded, ec);
    if (ec || !is_within_root(impl_->canonical_root, target_path)) {
        send_http_response(client.get(), 403, "Forbidden", "text/plain; charset=utf-8", "Forbidden", head_only);
        shutdown_write(client.get());
        return;
    }

    if (std::filesystem::is_directory(target_path, ec)) {
        target_path = target_path / "index.html";
    }

    if (!std::filesystem::exists(target_path, ec) || !std::filesystem::is_regular_file(target_path, ec)) {
        // Fallback to index.html for extensionless SPA routes
        if (!target_path.has_extension()) {
            const std::filesystem::path spa_index = impl_->canonical_root / "index.html";
            if (std::filesystem::exists(spa_index, ec) && std::filesystem::is_regular_file(spa_index, ec)) {
                target_path = spa_index;
            }
        }
    }

    if (!std::filesystem::exists(target_path, ec) || !std::filesystem::is_regular_file(target_path, ec)) {
        send_http_response(client.get(), 404, "Not Found", "text/plain; charset=utf-8", "Not Found", head_only);
        shutdown_write(client.get());
        return;
    }

    std::ifstream file(target_path, std::ios::binary);
    if (!file) {
        send_http_response(client.get(), 500, "Internal Server Error", "text/plain; charset=utf-8", "Read Error", head_only);
        shutdown_write(client.get());
        return;
    }

    std::string body((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    send_http_response(client.get(), 200, "OK", mime_type_for(target_path), body, head_only);
    shutdown_write(client.get());
}

} // namespace silicon_mind::app
