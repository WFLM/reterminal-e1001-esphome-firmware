#pragma once
// Plain HTTP/1.x GET over sockets, for the page PNGs.
// Accepts 200 only, rejects chunked transfer encoding, and reads either
// Content-Length bytes or up to the connection close.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace esphome {
namespace reterminal_e1001 {

constexpr size_t MAX_HTTP_HEADER_LINE_SIZE = 1024U;
constexpr size_t MAX_HTTP_HEADERS_SIZE = 8U * 1024U;

// "http://host[:port][/path?query]" -> host, port (default 80), path ("/" if empty).
bool parse_http_url(const std::string &url, std::string &host, uint16_t &port, std::string &path);

// Response head parser. Lines come without CRLF; the status line first.
class HttpHeaderParser {
 public:
  enum class Step : uint8_t { CONTINUE, DONE, FAILED };

  Step feed_status_line(const std::string &line);
  Step feed_header_line(const std::string &line);
  const std::string &content_type() const { return this->content_type_; }
  int64_t content_length() const { return this->content_length_; }

 private:
  std::string content_type_;
  int64_t content_length_{-1};
  size_t total_header_size_{0};
};

// GET url; 20 s send/receive timeouts; body limited to max_body_size bytes.
bool http_get(const std::string &url, const char *accept, size_t max_body_size, std::vector<uint8_t> &body,
              std::string &content_type);

}  // namespace reterminal_e1001
}  // namespace esphome
