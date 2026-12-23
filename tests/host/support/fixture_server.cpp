#include "fixture_server.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>

#include "trace.h"

namespace {

const char *reason_phrase(int status) {
  switch (status) {
    case 200:
      return "OK";
    case 400:
      return "Bad Request";
    case 404:
      return "Not Found";
    case 500:
      return "Internal Server Error";
    default:
      return "Status";
  }
}

void send_all(int fd, const std::string &data) {
  size_t sent = 0;
  while (sent < data.size()) {
    const ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
    if (n <= 0) {
      return;  // The client closed early (non-200, oversized body); that is allowed.
    }
    sent += static_cast<size_t>(n);
  }
}

}  // namespace

FixtureServer::~FixtureServer() { this->stop(); }

void FixtureServer::start() {
  if (this->running_) {
    return;
  }
  this->listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (this->listen_fd_ < 0) {
    throw std::runtime_error("FixtureServer: socket() failed");
  }
  const int one = 1;
  ::setsockopt(this->listen_fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = htons(this->port_);
  if (::bind(this->listen_fd_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 ||
      ::listen(this->listen_fd_, 8) != 0) {
    ::close(this->listen_fd_);
    this->listen_fd_ = -1;
    throw std::runtime_error(std::string("FixtureServer: bind/listen failed: ") + std::strerror(errno));
  }
  socklen_t length = sizeof(address);
  ::getsockname(this->listen_fd_, reinterpret_cast<sockaddr *>(&address), &length);
  this->port_ = ntohs(address.sin_port);
  this->running_ = true;
  this->thread_ = std::thread([this] { this->serve_(); });
}

void FixtureServer::stop() {
  if (!this->running_) {
    return;
  }
  this->running_ = false;
  ::shutdown(this->listen_fd_, SHUT_RDWR);
  if (this->thread_.joinable()) {
    this->thread_.join();  // before the socket goes: the thread still reads listen_fd_
  }
  ::close(this->listen_fd_);
  this->listen_fd_ = -1;
}

std::string FixtureServer::base_url() const { return "http://127.0.0.1:" + std::to_string(this->port_); }

void FixtureServer::set(const std::string &path, Response response) {
  std::lock_guard<std::mutex> lock(this->mutex_);
  this->routes_[path] = std::move(response);
}

void FixtureServer::clear(const std::string &path) {
  std::lock_guard<std::mutex> lock(this->mutex_);
  this->routes_.erase(path);
}

void FixtureServer::clear_all() {
  std::lock_guard<std::mutex> lock(this->mutex_);
  this->routes_.clear();
  this->request_counts_.clear();
}

size_t FixtureServer::requests(const std::string &path) const {
  std::lock_guard<std::mutex> lock(this->mutex_);
  const auto it = this->request_counts_.find(path);
  return it == this->request_counts_.end() ? 0 : it->second;
}

void FixtureServer::serve_() {
  while (this->running_) {
    pollfd waiting{this->listen_fd_, POLLIN, 0};
    const int ready = ::poll(&waiting, 1, 50);
    if (ready <= 0 || (waiting.revents & POLLIN) == 0) {
      continue;
    }
    const int client_fd = ::accept(this->listen_fd_, nullptr, nullptr);
    if (client_fd < 0) {
      continue;
    }
    this->handle_(client_fd);
  }
}

void FixtureServer::handle_(int client_fd) {
  // Read the whole request head before answering, so closing never resets a
  // connection that still has unread request bytes.
  std::string request;
  char buffer[1024];
  while (request.find("\r\n\r\n") == std::string::npos && request.size() < 65536) {
    const ssize_t n = ::recv(client_fd, buffer, sizeof(buffer), 0);
    if (n <= 0) {
      break;
    }
    request.append(buffer, static_cast<size_t>(n));
  }

  std::string path = "/";
  const size_t first_space = request.find(' ');
  const size_t second_space = first_space == std::string::npos ? std::string::npos : request.find(' ', first_space + 1);
  if (second_space != std::string::npos) {
    path = request.substr(first_space + 1, second_space - first_space - 1);
  }
  trace::add("HTTP GET " + path);

  Response response;
  bool found = false;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    ++this->request_counts_[path];
    const auto it = this->routes_.find(path);
    if (it != this->routes_.end()) {
      response = it->second;
      found = true;
    }
  }
  if (!found) {
    response.status = 404;
    response.content_type = "text/plain";
    response.body = "Not Found";
  }

  std::string head = "HTTP/1.1 " + std::to_string(response.status) + " " + reason_phrase(response.status) + "\r\n";
  if (!response.content_type.empty()) {
    head += "Content-Type: " + response.content_type + "\r\n";
  }
  if (response.send_content_length) {
    head += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
  }
  for (const std::string &header : response.extra_headers) {
    head += header + "\r\n";
  }
  head += "Connection: close\r\n\r\n";
  send_all(client_fd, head + response.body);

  ::shutdown(client_fd, SHUT_WR);
  while (::recv(client_fd, buffer, sizeof(buffer), 0) > 0) {
  }
  ::close(client_fd);
}
