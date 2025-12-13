#include "handler.h"
#include "../protocol/resp.h"
#include "../core/db.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <optional>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

static DB g_db;

static inline void to_lower_inplace(std::string& s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c){ return std::tolower(c); });
}

void serve_client(int client_fd) {
  std::string inbuf; inbuf.reserve(4096);
  char tmp[4096];
  bool in_pubsub_mode = false; // Track if client is in subscription mode

  while (true) {
    ssize_t n = ::recv(client_fd, tmp, sizeof(tmp), 0);
    if (n == 0) break;
    if (n < 0) break;

    inbuf.append(tmp, tmp + n);

    size_t pos = 0;
    while (true) {
      auto parsed = resp_parse_array_of_bulk_strings(inbuf, pos);
      if (!parsed) break;
      RespValue cmd = std::move(parsed->first);
      pos = parsed->second;

      if (cmd.array.empty()) {
        resp_send_error(client_fd, "empty command");
        continue;
      }

      std::string name = cmd.array[0];
      to_lower_inplace(name);

      if (name == "ping") {
        // PING -> +PONG
        resp_send_simple_string(client_fd, "PONG");

      } else if (name == "echo") {
        // ECHO <arg> -> bulk <arg>
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'echo'");
        } else {
          resp_send_bulk_string(client_fd, cmd.array[1]);
        }

      } else if (name == "set") {
        // SET key value [PX ms]
        if (cmd.array.size() != 3 && cmd.array.size() != 5) {
          resp_send_error(client_fd, "wrong number of arguments for 'set'");
          continue;
        }
        const std::string& key = cmd.array[1];
        const std::string& val = cmd.array[2];

        std::optional<std::chrono::milliseconds> px;
        if (cmd.array.size() == 5) {
          std::string opt = cmd.array[3]; to_lower_inplace(opt);
          if (opt != "px") {
            resp_send_error(client_fd, "syntax error");
            continue;
          }
          long long ms = 0;
          try {
            ms = std::stoll(cmd.array[4]);
          } catch (...) {
            resp_send_error(client_fd, "value is not an integer or out of range");
            continue;
          }
          if (ms < 0) {
            resp_send_error(client_fd, "invalid expire time in set");
            continue;
          }
          px = std::chrono::milliseconds(ms);
        }

        g_db.set(key, val, px);
        resp_send_simple_string(client_fd, "OK");

      } else if (name == "get") {
        // GET key -> bulk value or null bulk
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'get'");
          continue;
        }
        const std::string& key = cmd.array[1];
        auto v = g_db.get(key);
        if (v) resp_send_bulk_string(client_fd, *v);
        else   resp_send_null_bulk(client_fd);

      } else if (name == "rpush") {
        // RPUSH key element [element ...] -> append and return new length
        if (cmd.array.size() < 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'rpush'");
          continue;
        }
        const std::string& key = cmd.array[1];
        // Collect all elements from index 2 onwards
        std::vector<std::string> elements(cmd.array.begin() + 2, cmd.array.end());

        long long len = g_db.rpush(key, elements);
        resp_send_integer(client_fd, len);

      } else if (name == "lpush") {
        // LPUSH key element [element ...] -> prepend and return new length
        if (cmd.array.size() < 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'lpush'");
          continue;
        }
        const std::string& key = cmd.array[1];
        // Collect all elements from index 2 onwards
        std::vector<std::string> elements(cmd.array.begin() + 2, cmd.array.end());

        long long len = g_db.lpush(key, elements);
        resp_send_integer(client_fd, len);

      } else if (name == "lrange") {
        // LRANGE key start stop -> return array of elements
        if (cmd.array.size() != 4) {
          resp_send_error(client_fd, "wrong number of arguments for 'lrange'");
          continue;
        }
        const std::string& key = cmd.array[1];
        long long start = 0, stop = 0;
        try {
          start = std::stoll(cmd.array[2]);
          stop = std::stoll(cmd.array[3]);
        } catch (...) {
          resp_send_error(client_fd, "value is not an integer or out of range");
          continue;
        }
        
        auto result = g_db.lrange(key, start, stop);
        resp_send_array(client_fd, result);

      } else if (name == "llen") {
        // LLEN key -> return length as integer
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'llen'");
          continue;
        }
        const std::string& key = cmd.array[1];
        long long len = g_db.llen(key);
        resp_send_integer(client_fd, len);

      } else if (name == "lpop") {
        // LPOP key [count] -> remove and return first element(s)
        if (cmd.array.size() < 2 || cmd.array.size() > 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'lpop'");
          continue;
        }
        const std::string& key = cmd.array[1];
        long long count = 1;
        
        // If count is provided, parse it
        if (cmd.array.size() == 3) {
          try {
            count = std::stoll(cmd.array[2]);
          } catch (...) {
            resp_send_error(client_fd, "value is not an integer or out of range");
            continue;
          }
          if (count <= 0) {
            resp_send_error(client_fd, "value is out of range, must be positive");
            continue;
          }
        }
        
        auto result = g_db.lpop(key, count);
        
        // If single element requested (count=1), return as bulk string or null
        if (cmd.array.size() == 2) {
          if (result.empty()) {
            resp_send_null_bulk(client_fd);
          } else {
            resp_send_bulk_string(client_fd, result[0]);
          }
        } else {
          // Multiple elements requested, return as array
          resp_send_array(client_fd, result);
        }

      } else if (name == "blpop") {
        // BLPOP key timeout -> block until element available or timeout
        if (cmd.array.size() != 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'blpop'");
          continue;
        }
        const std::string& key = cmd.array[1];
        int timeout = 0;
        
        try {
          timeout = std::stoi(cmd.array[2]);
        } catch (...) {
          resp_send_error(client_fd, "timeout is not an integer or out of range");
          continue;
        }
        
        // Call blpop (may block)
        auto result = g_db.blpop(key, timeout);
        
        if (result) {
          // Return array [key, value]
          std::vector<std::string> arr = {result->first, result->second};
          resp_send_array(client_fd, arr);
        } else {
          // Timeout or no result - return null array
          static const char null_arr[] = "*-1\r\n";
          (void)::send(client_fd, null_arr, sizeof(null_arr) - 1, 0);
        }

      } else if (name == "type") {
        // TYPE key -> return type of value
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'type'");
          continue;
        }
        const std::string& key = cmd.array[1];
        std::string type_str = g_db.type(key);
        resp_send_simple_string(client_fd, type_str.c_str());

      } else if (name == "xadd") {
        // XADD key id field value [field value ...]
        if (cmd.array.size() < 5 || (cmd.array.size() - 3) % 2 != 0) {
          resp_send_error(client_fd, "wrong number of arguments for 'xadd'");
          continue;
        }
        const std::string& key = cmd.array[1];
        const std::string& id = cmd.array[2];
        
        // Parse field-value pairs
        std::vector<std::pair<std::string, std::string>> fields;
        for (size_t i = 3; i < cmd.array.size(); i += 2) {
          fields.push_back({cmd.array[i], cmd.array[i + 1]});
        }
        
        std::string result_id = g_db.xadd(key, id, fields);
        resp_send_bulk_string(client_fd, result_id);

      } else if (name == "hset") {
        // HSET key field value
        if (cmd.array.size() != 4) {
          resp_send_error(client_fd, "wrong number of arguments for 'hset'");
          continue;
        }
        const std::string& key = cmd.array[1];
        const std::string& field = cmd.array[2];
        const std::string& value = cmd.array[3];
        
        long long result = g_db.hset(key, field, value);
        resp_send_integer(client_fd, result);

      } else if (name == "hget") {
        // HGET key field
        if (cmd.array.size() != 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'hget'");
          continue;
        }
        const std::string& key = cmd.array[1];
        const std::string& field = cmd.array[2];
        
        auto result = g_db.hget(key, field);
        if (result) {
          resp_send_bulk_string(client_fd, *result);
        } else {
          resp_send_null_bulk(client_fd);
        }

      } else if (name == "hgetall") {
        // HGETALL key
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'hgetall'");
          continue;
        }
        const std::string& key = cmd.array[1];
        
        auto result = g_db.hgetall(key);
        resp_send_array(client_fd, result);

      } else if (name == "hdel") {
        // HDEL key field [field ...]
        if (cmd.array.size() < 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'hdel'");
          continue;
        }
        const std::string& key = cmd.array[1];
        std::vector<std::string> fields(cmd.array.begin() + 2, cmd.array.end());
        
        long long result = g_db.hdel(key, fields);
        resp_send_integer(client_fd, result);

      } else if (name == "hexists") {
        // HEXISTS key field
        if (cmd.array.size() != 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'hexists'");
          continue;
        }
        const std::string& key = cmd.array[1];
        const std::string& field = cmd.array[2];
        
        bool result = g_db.hexists(key, field);
        resp_send_integer(client_fd, result ? 1 : 0);

      } else if (name == "hlen") {
        // HLEN key
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'hlen'");
          continue;
        }
        const std::string& key = cmd.array[1];
        
        long long result = g_db.hlen(key);
        resp_send_integer(client_fd, result);

      } else if (name == "sadd") {
        // SADD key member [member ...]
        if (cmd.array.size() < 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'sadd'");
          continue;
        }
        const std::string& key = cmd.array[1];
        std::vector<std::string> members(cmd.array.begin() + 2, cmd.array.end());
        
        long long result = g_db.sadd(key, members);
        resp_send_integer(client_fd, result);

      } else if (name == "smembers") {
        // SMEMBERS key
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'smembers'");
          continue;
        }
        const std::string& key = cmd.array[1];
        
        auto result = g_db.smembers(key);
        resp_send_array(client_fd, result);

      } else if (name == "sismember") {
        // SISMEMBER key member
        if (cmd.array.size() != 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'sismember'");
          continue;
        }
        const std::string& key = cmd.array[1];
        const std::string& member = cmd.array[2];
        
        bool result = g_db.sismember(key, member);
        resp_send_integer(client_fd, result ? 1 : 0);

      } else if (name == "srem") {
        // SREM key member [member ...]
        if (cmd.array.size() < 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'srem'");
          continue;
        }
        const std::string& key = cmd.array[1];
        std::vector<std::string> members(cmd.array.begin() + 2, cmd.array.end());
        
        long long result = g_db.srem(key, members);
        resp_send_integer(client_fd, result);

      } else if (name == "scard") {
        // SCARD key
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'scard'");
          continue;
        }
        const std::string& key = cmd.array[1];
        
        long long result = g_db.scard(key);
        resp_send_integer(client_fd, result);

      } else if (name == "sinter") {
        // SINTER key [key ...]
        if (cmd.array.size() < 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'sinter'");
          continue;
        }
        std::vector<std::string> keys(cmd.array.begin() + 1, cmd.array.end());
        
        auto result = g_db.sinter(keys);
        resp_send_array(client_fd, result);

      } else if (name == "del") {
        // DEL key [key ...]
        if (cmd.array.size() < 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'del'");
          continue;
        }
        std::vector<std::string> keys(cmd.array.begin() + 1, cmd.array.end());
        
        long long result = g_db.del(keys);
        resp_send_integer(client_fd, result);

      } else if (name == "exists") {
        // EXISTS key
        if (cmd.array.size() != 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'exists'");
          continue;
        }
        const std::string& key = cmd.array[1];
        
        bool result = g_db.exists(key);
        resp_send_integer(client_fd, result ? 1 : 0);

      } else if (name == "subscribe") {
        // SUBSCRIBE channel [channel ...]
        if (cmd.array.size() < 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'subscribe'");
          continue;
        }
        
        in_pubsub_mode = true;
        for (size_t i = 1; i < cmd.array.size(); i++) {
          const std::string& channel = cmd.array[i];
          g_db.subscribe(client_fd, channel);
          
          // Send subscription confirmation: *3\r\n$9\r\nsubscribe\r\n$<len>\r\n<channel>\r\n:<count>\r\n
          auto subs = g_db.get_subscriptions(client_fd);
          auto psubs = g_db.get_pattern_subscriptions(client_fd);
          long long total = subs.size() + psubs.size();
          
          std::string response = "*3\r\n$9\r\nsubscribe\r\n";
          response += "$" + std::to_string(channel.size()) + "\r\n" + channel + "\r\n";
          response += ":" + std::to_string(total) + "\r\n";
          ::send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
        }

      } else if (name == "unsubscribe") {
        // UNSUBSCRIBE [channel [channel ...]]
        if (cmd.array.size() == 1) {
          // Unsubscribe from all channels
          auto channels = g_db.get_subscriptions(client_fd);
          for (const auto& channel : channels) {
            g_db.unsubscribe(client_fd, channel);
          }
          
          // Send unsubscribe confirmation
          std::string response = "*3\r\n$11\r\nunsubscribe\r\n$-1\r\n:0\r\n";
          ::send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
          
          auto psubs = g_db.get_pattern_subscriptions(client_fd);
          if (psubs.empty()) {
            in_pubsub_mode = false;
          }
        } else {
          for (size_t i = 1; i < cmd.array.size(); i++) {
            const std::string& channel = cmd.array[i];
            g_db.unsubscribe(client_fd, channel);
            
            auto subs = g_db.get_subscriptions(client_fd);
            auto psubs = g_db.get_pattern_subscriptions(client_fd);
            long long total = subs.size() + psubs.size();
            
            std::string response = "*3\r\n$11\r\nunsubscribe\r\n";
            response += "$" + std::to_string(channel.size()) + "\r\n" + channel + "\r\n";
            response += ":" + std::to_string(total) + "\r\n";
            ::send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
            
            if (total == 0) {
              in_pubsub_mode = false;
            }
          }
        }

      } else if (name == "psubscribe") {
        // PSUBSCRIBE pattern [pattern ...]
        if (cmd.array.size() < 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'psubscribe'");
          continue;
        }
        
        in_pubsub_mode = true;
        for (size_t i = 1; i < cmd.array.size(); i++) {
          const std::string& pattern = cmd.array[i];
          g_db.psubscribe(client_fd, pattern);
          
          auto subs = g_db.get_subscriptions(client_fd);
          auto psubs = g_db.get_pattern_subscriptions(client_fd);
          long long total = subs.size() + psubs.size();
          
          std::string response = "*3\r\n$10\r\npsubscribe\r\n";
          response += "$" + std::to_string(pattern.size()) + "\r\n" + pattern + "\r\n";
          response += ":" + std::to_string(total) + "\r\n";
          ::send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
        }

      } else if (name == "punsubscribe") {
        // PUNSUBSCRIBE [pattern [pattern ...]]
        if (cmd.array.size() == 1) {
          // Unsubscribe from all patterns
          auto patterns = g_db.get_pattern_subscriptions(client_fd);
          for (const auto& pattern : patterns) {
            g_db.punsubscribe(client_fd, pattern);
          }
          
          std::string response = "*3\r\n$12\r\npunsubscribe\r\n$-1\r\n:0\r\n";
          ::send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
          
          auto subs = g_db.get_subscriptions(client_fd);
          if (subs.empty()) {
            in_pubsub_mode = false;
          }
        } else {
          for (size_t i = 1; i < cmd.array.size(); i++) {
            const std::string& pattern = cmd.array[i];
            g_db.punsubscribe(client_fd, pattern);
            
            auto subs = g_db.get_subscriptions(client_fd);
            auto psubs = g_db.get_pattern_subscriptions(client_fd);
            long long total = subs.size() + psubs.size();
            
            std::string response = "*3\r\n$12\r\npunsubscribe\r\n";
            response += "$" + std::to_string(pattern.size()) + "\r\n" + pattern + "\r\n";
            response += ":" + std::to_string(total) + "\r\n";
            ::send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
            
            if (total == 0) {
              in_pubsub_mode = false;
            }
          }
        }

      } else if (name == "publish") {
        // PUBLISH channel message
        if (cmd.array.size() != 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'publish'");
          continue;
        }
        const std::string& channel = cmd.array[1];
        const std::string& message = cmd.array[2];
        
        long long recipients = g_db.publish(channel, message);
        resp_send_integer(client_fd, recipients);

      } else if (name == "memory") {
        // MEMORY subcommand [args...]
        if (cmd.array.size() < 2) {
          resp_send_error(client_fd, "wrong number of arguments for 'memory'");
          continue;
        }
        
        std::string subcmd = cmd.array[1];
        to_lower_inplace(subcmd);
        
        if (subcmd == "stats") {
          // MEMORY STATS
          std::string stats = g_db.get_memory_stats();
          resp_send_bulk_string(client_fd, stats);
          
        } else if (subcmd == "usage") {
          // MEMORY USAGE key
          if (cmd.array.size() != 3) {
            resp_send_error(client_fd, "wrong number of arguments for 'memory usage'");
            continue;
          }
          const std::string& key = cmd.array[2];
          size_t usage = g_db.get_memory_usage(key);
          
          if (usage == 0 && !g_db.exists(key)) {
            resp_send_null_bulk(client_fd);
          } else {
            resp_send_integer(client_fd, static_cast<long long>(usage));
          }
          
        } else {
          std::string err = "unknown MEMORY subcommand '" + subcmd + "'";
          resp_send_error(client_fd, err.c_str());
        }

      } else if (name == "config") {
        // CONFIG GET|SET parameter [value]
        if (cmd.array.size() < 3) {
          resp_send_error(client_fd, "wrong number of arguments for 'config'");
          continue;
        }
        
        std::string subcmd = cmd.array[1];
        to_lower_inplace(subcmd);
        
        if (subcmd == "set") {
          if (cmd.array.size() != 4) {
            resp_send_error(client_fd, "wrong number of arguments for 'config set'");
            continue;
          }
          
          std::string param = cmd.array[2];
          to_lower_inplace(param);
          const std::string& value = cmd.array[3];
          
          if (param == "maxmemory") {
            size_t bytes = std::stoull(value);
            g_db.set_max_memory(bytes);
            resp_send_simple_string(client_fd, "OK");
            
          } else if (param == "maxmemory-policy") {
            g_db.set_eviction_policy(value);
            resp_send_simple_string(client_fd, "OK");
            
          } else {
            resp_send_error(client_fd, "unsupported CONFIG parameter");
          }
          
        } else if (subcmd == "get") {
          std::string param = cmd.array[2];
          to_lower_inplace(param);
          
          if (param == "maxmemory") {
            size_t maxmem = g_db.get_memory_manager().get_max_memory();
            resp_send_array(client_fd, {param, std::to_string(maxmem)});
            
          } else if (param == "maxmemory-policy") {
            // Return policy name
            resp_send_array(client_fd, {param, "allkeys-lru"}); // Simplified
            
          } else {
            resp_send_array(client_fd, {});
          }
          
        } else {
          std::string err = "unknown CONFIG subcommand '" + subcmd + "'";
          resp_send_error(client_fd, err.c_str());
        }

      } else if (in_pubsub_mode) {
        // In pubsub mode, only pub/sub commands are allowed
        resp_send_error(client_fd, "only (P)SUBSCRIBE / (P)UNSUBSCRIBE / PING / QUIT are allowed in this context");

      } else {
        resp_send_error(client_fd, "unknown command");
      }
    }

    if (pos > 0) inbuf.erase(0, pos); // keep partial trailing data
  }
  
  // Cleanup subscriptions when client disconnects
  g_db.cleanup_client_subscriptions(client_fd);

  ::close(client_fd);
}
