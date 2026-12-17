#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Minimal HTTP/1.1 server on 127.0.0.1 for the host tests. Serves one
// connection at a time on a background thread and records "HTTP GET <path>"
// into the trace when a request arrives, before it responds.
class FixtureServer {
 public:
  struct Response {
    int status = 200;
    std::string content_type;
    std::string body;
    bool send_content_length = true;
    std::vector<std::string> extra_headers;
  };

  FixtureServer() = default;
  FixtureServer(const FixtureServer &) = delete;
  FixtureServer &operator=(const FixtureServer &) = delete;
  ~FixtureServer();

  // Binds an ephemeral port the first time; after stop() it binds the same port again.
  void start();
  void stop();
  uint16_t port() const { return this->port_; }
  std::string base_url() const;

  void set(const std::string &path, Response response);
  void clear(const std::string &path);
  void clear_all();
  size_t requests(const std::string &path) const;

 private:
  void serve_();
  void handle_(int client_fd);

  mutable std::mutex mutex_;
  std::map<std::string, Response> routes_;
  std::map<std::string, size_t> request_counts_;
  std::thread thread_;
  std::atomic<bool> running_{false};
  int listen_fd_{-1};
  uint16_t port_{0};
};
