#include "http_client.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cinttypes>
#include <cstdlib>

#ifdef RETERMINAL_E1001_HOST_TEST
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#else
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <unistd.h>
#endif

#include "platform.h"

namespace esphome {
namespace reterminal_e1001 {

namespace {

static const char *const TAG = "reterminal_e1001";

bool socket_send_all(int socket_fd, const char *data, size_t len) {
  size_t sent = 0;
  while (sent < len) {
    const ssize_t bytes_sent = ::send(socket_fd, data + sent, len - sent, 0);
    if (bytes_sent <= 0) {
      return false;
    }
    sent += static_cast<size_t>(bytes_sent);
  }
  return true;
}

bool socket_read_line(int socket_fd, std::string &line, size_t max_length) {
  line.clear();

  while (true) {
    char ch = '\0';
    const ssize_t bytes_read = ::recv(socket_fd, &ch, 1, 0);
    if (bytes_read <= 0) {
      return false;
    }

    if (ch == '\n') {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      return true;
    }

    if (line.size() >= max_length) {
      return false;
    }
    line.push_back(ch);
  }
}

int open_http_socket(const std::string &host, uint16_t port) {
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;

  addrinfo *result = nullptr;
  const std::string port_string = std::to_string(port);
  if (::getaddrinfo(host.c_str(), port_string.c_str(), &hints, &result) != 0 || result == nullptr) {
    return -1;
  }

  int socket_fd = -1;
  for (addrinfo *current = result; current != nullptr; current = current->ai_next) {
    socket_fd = ::socket(current->ai_family, current->ai_socktype, current->ai_protocol);
    if (socket_fd < 0) {
      continue;
    }

    timeval timeout{};
    timeout.tv_sec = 20;
    timeout.tv_usec = 0;
    ::setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    ::setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    if (::connect(socket_fd, current->ai_addr, current->ai_addrlen) == 0) {
      break;
    }

    ::close(socket_fd);
    socket_fd = -1;
  }

  ::freeaddrinfo(result);
  return socket_fd;
}

std::string trim_ascii(const std::string &value) {
  const size_t start = value.find_first_not_of(" \t");
  if (start == std::string::npos) {
    return "";
  }

  const size_t end = value.find_last_not_of(" \t");
  return value.substr(start, end - start + 1U);
}

}  // namespace

bool parse_http_url(
    const std::string &url,
    std::string &host,
    uint16_t &port,
    std::string &path) {
  static const std::string scheme = "http://";
  if (url.rfind(scheme, 0) != 0) {
    return false;
  }

  const size_t host_start = scheme.size();
  const size_t path_start = url.find('/', host_start);
  const std::string authority =
      path_start == std::string::npos ? url.substr(host_start) : url.substr(host_start, path_start - host_start);

  if (authority.empty()) {
    return false;
  }

  const size_t port_separator = authority.rfind(':');
  if (port_separator == std::string::npos) {
    host = authority;
    port = 80;
  } else {
    host = authority.substr(0, port_separator);
    const std::string port_str = authority.substr(port_separator + 1);
    if (host.empty() || port_str.empty()) {
      return false;
    }

    const long parsed_port = strtol(port_str.c_str(), nullptr, 10);
    if (parsed_port <= 0 || parsed_port > 65535) {
      return false;
    }
    port = static_cast<uint16_t>(parsed_port);
  }

  path = path_start == std::string::npos ? "/" : url.substr(path_start);
  return true;
}

HttpHeaderParser::Step HttpHeaderParser::feed_status_line(const std::string &status_line) {
  this->total_header_size_ = status_line.size() + 2U;

  if (status_line.rfind("HTTP/1.1 200", 0) != 0 && status_line.rfind("HTTP/1.0 200", 0) != 0) {
    E1001_LOGE(TAG, "Unexpected HTTP status line: %s", status_line.c_str());
    return Step::FAILED;
  }
  return Step::CONTINUE;
}

HttpHeaderParser::Step HttpHeaderParser::feed_header_line(const std::string &header_line) {
  if (this->total_header_size_ > MAX_HTTP_HEADERS_SIZE - header_line.size() - 2U) {
    E1001_LOGE(TAG, "HTTP headers exceed %zu-byte limit", MAX_HTTP_HEADERS_SIZE);
    return Step::FAILED;
  }
  this->total_header_size_ += header_line.size() + 2U;

  if (header_line.empty()) {
    return Step::DONE;
  }

  std::string lower = header_line;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });

  if (lower.rfind("transfer-encoding:", 0) == 0 && lower.find("chunked") != std::string::npos) {
    E1001_LOGE(TAG, "Chunked HTTP responses are not supported");
    return Step::FAILED;
  }

  if (lower.rfind("content-type:", 0) == 0) {
    this->content_type_ = trim_ascii(header_line.substr(13));
    return Step::CONTINUE;
  }

  if (lower.rfind("content-length:", 0) == 0) {
    const std::string value = trim_ascii(header_line.substr(15));
    char *parse_end = nullptr;
    errno = 0;
    const long long parsed_length = strtoll(value.c_str(), &parse_end, 10);
    if (errno == ERANGE || parse_end == value.c_str() || *parse_end != '\0' ||
        parsed_length < 0) {
      E1001_LOGE(TAG, "Invalid HTTP content length: %s", value.c_str());
      return Step::FAILED;
    }
    if (this->content_length_ >= 0 && this->content_length_ != parsed_length) {
      E1001_LOGE(TAG, "Conflicting HTTP content lengths");
      return Step::FAILED;
    }
    this->content_length_ = parsed_length;
  }
  return Step::CONTINUE;
}

namespace {

bool read_http_response_headers(
    int socket_fd,
    std::string &content_type,
    int64_t &content_length) {
  content_type.clear();
  content_length = -1;
  HttpHeaderParser parser;

  std::string status_line;
  if (!socket_read_line(socket_fd, status_line, MAX_HTTP_HEADER_LINE_SIZE)) {
    E1001_LOGE(TAG, "Unable to read HTTP status line");
    return false;
  }
  if (parser.feed_status_line(status_line) == HttpHeaderParser::Step::FAILED) {
    return false;
  }

  while (true) {
    std::string header_line;
    if (!socket_read_line(socket_fd, header_line, MAX_HTTP_HEADER_LINE_SIZE)) {
      E1001_LOGE(TAG, "Unable to read HTTP header line");
      return false;
    }
    const HttpHeaderParser::Step step = parser.feed_header_line(header_line);
    if (step == HttpHeaderParser::Step::FAILED) {
      return false;
    }
    if (step == HttpHeaderParser::Step::DONE) {
      content_type = parser.content_type();
      content_length = parser.content_length();
      return true;
    }
  }
}

bool read_http_body(
    int socket_fd,
    std::vector<uint8_t> &body,
    int64_t content_length,
    size_t max_body_size) {
  body.clear();

  if (content_length >= 0) {
    if (static_cast<uint64_t>(content_length) > max_body_size) {
      E1001_LOGE(TAG, "HTTP body exceeds %zu-byte limit", max_body_size);
      return false;
    }
    body.resize(static_cast<size_t>(content_length));
    size_t total_read = 0;
    while (total_read < body.size()) {
      const ssize_t bytes_read = ::recv(socket_fd, body.data() + total_read, body.size() - total_read, 0);
      if (bytes_read <= 0) {
        return false;
      }
      total_read += static_cast<size_t>(bytes_read);
    }
    return true;
  }

  std::array<uint8_t, 1024> chunk{};
  while (true) {
    const ssize_t bytes_read = ::recv(socket_fd, chunk.data(), chunk.size(), 0);
    if (bytes_read < 0) {
      return false;
    }
    if (bytes_read == 0) {
      return true;
    }
    const size_t received_size = static_cast<size_t>(bytes_read);
    if (received_size > max_body_size - body.size()) {
      E1001_LOGE(TAG, "HTTP body exceeds %zu-byte limit", max_body_size);
      return false;
    }
    body.insert(body.end(), chunk.begin(), chunk.begin() + received_size);
  }
}

}  // namespace

bool http_get(
    const std::string &url,
    const char *accept,
    size_t max_body_size,
    std::vector<uint8_t> &body,
    std::string &content_type) {
  std::string host;
  std::string path;
  uint16_t port = 80;
  if (!parse_http_url(url, host, port, path)) {
    E1001_LOGE(TAG, "Only plain HTTP URLs are supported: %s", url.c_str());
    return false;
  }

  const int socket_fd = open_http_socket(host, port);
  if (socket_fd < 0) {
    E1001_LOGE(TAG, "Unable to connect to %s:%u", host.c_str(), port);
    return false;
  }
  E1001_LOGD(TAG, "Connected to %s:%u", host.c_str(), port);

  const std::string host_header = port == 80 ? host : host + ":" + std::to_string(port);
  const std::string request =
      "GET " + path + " HTTP/1.1\r\nHost: " + host_header +
      "\r\nConnection: close\r\nAccept: " + accept + "\r\nUser-Agent: esphome-e1001\r\n\r\n";
  if (!socket_send_all(socket_fd, request.c_str(), request.size())) {
    E1001_LOGE(TAG, "Unable to send HTTP request");
    ::close(socket_fd);
    return false;
  }

  int64_t content_length = -1;
  if (!read_http_response_headers(socket_fd, content_type, content_length)) {
    ::close(socket_fd);
    return false;
  }
  E1001_LOGD(TAG, "HTTP headers read, content_length=%" PRId64, content_length);

  const bool ok = read_http_body(socket_fd, body, content_length, max_body_size);
  ::close(socket_fd);

  if (!ok) {
    E1001_LOGE(TAG, "Unable to read HTTP response body");
    return false;
  }
  return true;
}

}  // namespace reterminal_e1001
}  // namespace esphome
