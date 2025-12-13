#include "resp.h"
#include <string>
#include <optional>
#include <utility>
#include <sys/socket.h>

std::optional<std::pair<long long, size_t>>
resp_parse_int_crlf(const std::string& buf, size_t pos) {
  size_t i = pos;
  bool neg = false;
  if (i >= buf.size()) return std::nullopt;
  if (buf[i] == '-') { neg = true; ++i; }
  if (i >= buf.size()) return std::nullopt;
  long long v = 0;
  for (; i < buf.size(); ++i) {
    char c = buf[i];
    if (c == '\r') {
      if (i + 1 >= buf.size() || buf[i + 1] != '\n') return std::nullopt;
      return std::make_pair(neg ? -v : v, i + 2);
    }
    if (c < '0' || c > '9') return std::nullopt;
    v = v * 10 + (c - '0');
  }
  return std::nullopt;
}

std::optional<std::pair<std::string, size_t>>
resp_parse_bulk(const std::string& buf, size_t pos) {
  if (pos >= buf.size() || buf[pos] != '$') return std::nullopt;
  auto lenres = resp_parse_int_crlf(buf, pos + 1);
  if (!lenres) return std::nullopt;
  long long len = lenres->first;
  size_t p = lenres->second;
  if (len < 0) return std::make_pair(std::string{}, p);
  if (p + static_cast<size_t>(len) + 2 > buf.size()) return std::nullopt;
  std::string s = buf.substr(p, static_cast<size_t>(len));
  if (buf[p + len] != '\r' || buf[p + len + 1] != '\n') return std::nullopt;
  return std::make_pair(std::move(s), p + static_cast<size_t>(len) + 2);
}

std::optional<std::pair<RespValue, size_t>>
resp_parse_array_of_bulk_strings(const std::string& buf, size_t pos) {
  if (pos >= buf.size() || buf[pos] != '*') return std::nullopt;
  auto countres = resp_parse_int_crlf(buf, pos + 1);
  if (!countres) return std::nullopt;
  long long n = countres->first;
  size_t p = countres->second;
  if (n < 0) { RespValue v; return std::make_pair(std::move(v), p); }
  RespValue v; v.array.reserve(static_cast<size_t>(n));
  for (long long i = 0; i < n; ++i) {
    auto b = resp_parse_bulk(buf, p);
    if (!b) return std::nullopt;
    v.array.push_back(std::move(b->first));
    p = b->second;
  }
  return std::make_pair(std::move(v), p);
}

static inline void send_all(int fd, const std::string& s) {
  (void)::send(fd, s.data(), s.size(), 0);
}

void resp_send_simple_string(int fd, const char* s) {
  std::string out; out += '+'; out += s; out += "\r\n";
  send_all(fd, out);
}
void resp_send_bulk_string(int fd, const std::string& s) {
  std::string out;
  out.reserve(1 + 20 + 2 + s.size() + 2);
  out += '$'; out += std::to_string(s.size()); out += "\r\n";
  out += s; out += "\r\n";
  send_all(fd, out);
}
void resp_send_null_bulk(int fd) {
  static const char k[] = "$-1\r\n";
  (void)::send(fd, k, sizeof(k) - 1, 0);
}
void resp_send_error(int fd, const char* msg) {
  std::string out = "-ERR "; out += msg; out += "\r\n";
  send_all(fd, out);
}
void resp_send_integer(int fd, long long v) {
  std::string out = ":" + std::to_string(v) + "\r\n";
  send_all(fd, out);
}

void resp_send_array(int fd, const std::vector<std::string>& arr) {
  std::string out;
  out.reserve(256);  // reasonable initial size
  out += '*';
  out += std::to_string(arr.size());
  out += "\r\n";
  
  for (const auto& s : arr) {
    out += '$';
    out += std::to_string(s.size());
    out += "\r\n";
    out += s;
    out += "\r\n";
  }
  
  send_all(fd, out);
}
