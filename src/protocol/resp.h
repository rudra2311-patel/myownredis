#pragma once
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct RespValue {
  std::vector<std::string> array; // argv as bulk strings
};

std::optional<std::pair<long long, size_t>>
resp_parse_int_crlf(const std::string& buf, size_t pos);

std::optional<std::pair<std::string, size_t>>
resp_parse_bulk(const std::string& buf, size_t pos);

std::optional<std::pair<RespValue, size_t>>
resp_parse_array_of_bulk_strings(const std::string& buf, size_t pos);

// writers
void resp_send_simple_string(int fd, const char* s);
void resp_send_bulk_string(int fd, const std::string& s);
void resp_send_null_bulk(int fd);
void resp_send_error(int fd, const char* msg);
void resp_send_integer(int fd, long long v);
void resp_send_array(int fd, const std::vector<std::string>& arr);
