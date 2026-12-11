#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace silicon_mind::app {

class LocalAssetServer {
public:
    explicit LocalAssetServer(std::filesystem::path root_dir);
    ~LocalAssetServer();

    LocalAssetServer(const LocalAssetServer&) = delete;
    LocalAssetServer& operator=(const LocalAssetServer&) = delete;

    [[nodiscard]] bool start();
    void stop();

    [[nodiscard]] bool is_running() const noexcept { return running_.load(); }
    [[nodiscard]] std::uint16_t port() const noexcept { return port_; }
    [[nodiscard]] std::string url() const;

private:
    struct Impl;

    void accept_loop();
    void handle_client(std::uintptr_t client_socket);

    std::filesystem::path root_dir_;
    std::unique_ptr<Impl> impl_;
    std::atomic<bool> running_{false};
    std::uint16_t port_{0};
    std::thread accept_thread_;

    std::mutex client_mutex_;
    std::condition_variable client_cv_;
    std::size_t active_clients_{0};
};

} // namespace silicon_mind::app
