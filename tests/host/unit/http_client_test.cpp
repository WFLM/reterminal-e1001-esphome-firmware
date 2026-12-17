#include <string>
#include <vector>

#include "check.h"
#include "fixture_server.h"
#include "http_client.h"

using namespace esphome::reterminal_e1001;
using Step = HttpHeaderParser::Step;

TEST_CASE(url_with_path_and_query) {
  std::string host, path;
  uint16_t port = 0;
  CHECK(parse_http_url("http://h/a/b?x=1&y=2", host, port, path));
  CHECK_EQ(host, std::string("h"));
  CHECK_EQ(port, 80);
  CHECK_EQ(path, std::string("/a/b?x=1&y=2"));
}

TEST_CASE(url_with_port_and_no_path) {
  std::string host, path;
  uint16_t port = 0;
  CHECK(parse_http_url("http://h:8123", host, port, path));
  CHECK_EQ(host, std::string("h"));
  CHECK_EQ(port, 8123);
  CHECK_EQ(path, std::string("/"));
}

TEST_CASE(url_rejections) {
  std::string host, path;
  uint16_t port = 0;
  for (const char *url : {"https://h/", "http:///x", "http://:80/", "http://h:0/", "http://h:65536/", "http://h:/"}) {
    if (parse_http_url(url, host, port, path)) {
      check::fail(__FILE__, __LINE__, std::string("accepted ") + url);
    }
  }
}

TEST_CASE(status_lines) {
  CHECK(HttpHeaderParser().feed_status_line("HTTP/1.1 200 OK") == Step::CONTINUE);
  CHECK(HttpHeaderParser().feed_status_line("HTTP/1.0 200 OK") == Step::CONTINUE);
  CHECK(HttpHeaderParser().feed_status_line("HTTP/1.1 404 Not Found") == Step::FAILED);
  CHECK(HttpHeaderParser().feed_status_line("HTTP/2 200") == Step::FAILED);
}

TEST_CASE(chunked_is_rejected) {
  HttpHeaderParser p;
  p.feed_status_line("HTTP/1.1 200 OK");
  CHECK(p.feed_header_line("Transfer-Encoding: chunked") == Step::FAILED);
}

TEST_CASE(content_type_is_trimmed) {
  HttpHeaderParser p;
  p.feed_status_line("HTTP/1.1 200 OK");
  CHECK(p.feed_header_line("Content-Type:  image/png ") == Step::CONTINUE);
  CHECK_EQ(p.content_type(), std::string("image/png"));
}

TEST_CASE(content_length_repeats_must_agree) {
  HttpHeaderParser p;
  p.feed_status_line("HTTP/1.1 200 OK");
  CHECK(p.feed_header_line("Content-Length: 12") == Step::CONTINUE);
  CHECK(p.feed_header_line("content-length: 12") == Step::CONTINUE);
  CHECK_EQ(p.content_length(), 12);
  CHECK(p.feed_header_line("Content-Length: 13") == Step::FAILED);
}

TEST_CASE(content_length_must_be_a_number) {
  for (const char *line : {"Content-Length: -1", "Content-Length: 1x"}) {
    HttpHeaderParser p;
    p.feed_status_line("HTTP/1.1 200 OK");
    CHECK(p.feed_header_line(line) == Step::FAILED);
  }
}

TEST_CASE(empty_line_ends_headers) {
  HttpHeaderParser p;
  p.feed_status_line("HTTP/1.1 200 OK");
  CHECK(p.feed_header_line("") == Step::DONE);
  CHECK_EQ(p.content_length(), -1);
}

TEST_CASE(headers_size_limit) {
  HttpHeaderParser p;
  p.feed_status_line("HTTP/1.1 200 OK");
  const std::string line = "X-Pad: " + std::string(993, 'a');  // 1000 characters
  for (int i = 0; i < 8; ++i) {
    CHECK(p.feed_header_line(line) == Step::CONTINUE);
  }
  CHECK(p.feed_header_line(line) == Step::FAILED);
}

namespace {

struct Server {
  FixtureServer server;
  Server() { this->server.start(); }
  std::string url(const std::string &path) const { return this->server.base_url() + path; }
};

}  // namespace

TEST_CASE(get_with_content_length) {
  Server s;
  s.server.set("/b", {200, "text/plain", "hello world", true, {}});
  std::vector<uint8_t> body;
  std::string type;
  CHECK(http_get(s.url("/b"), "*/*", 1024, body, type));
  CHECK_EQ(std::string(body.begin(), body.end()), std::string("hello world"));
  CHECK_EQ(type, std::string("text/plain"));
}

TEST_CASE(get_without_content_length_reads_to_close) {
  Server s;
  s.server.set("/b", {200, "text/plain", "streamed body", false, {}});
  std::vector<uint8_t> body;
  std::string type;
  CHECK(http_get(s.url("/b"), "*/*", 1024, body, type));
  CHECK_EQ(std::string(body.begin(), body.end()), std::string("streamed body"));
}

TEST_CASE(get_rejects_oversized_body) {
  Server s;
  s.server.set("/sized", {200, "text/plain", std::string(64, 'x'), true, {}});
  s.server.set("/streamed", {200, "text/plain", std::string(4000, 'x'), false, {}});
  std::vector<uint8_t> body;
  std::string type;
  CHECK(!http_get(s.url("/sized"), "*/*", 63, body, type));
  CHECK(!http_get(s.url("/streamed"), "*/*", 3999, body, type));
}

TEST_CASE(get_rejects_chunked_404_and_refused) {
  Server s;
  s.server.set("/chunked", {200, "text/plain", "x", true, {"Transfer-Encoding: chunked"}});
  std::vector<uint8_t> body;
  std::string type;
  CHECK(!http_get(s.url("/chunked"), "*/*", 1024, body, type));
  CHECK(!http_get(s.url("/missing"), "*/*", 1024, body, type));
  const std::string refused = s.url("/b");
  s.server.stop();
  CHECK(!http_get(refused, "*/*", 1024, body, type));
}

TEST_CASE(get_sends_query_string) {
  Server s;
  s.server.set("/p?v=3", {200, "image/png", "png", true, {}});
  std::vector<uint8_t> body;
  std::string type;
  CHECK(http_get(s.url("/p?v=3"), "image/png", 1024, body, type));
  CHECK_EQ(s.server.requests("/p?v=3"), 1u);
}
