#pragma once
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>
#include <mutex>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include "../memory/manager.h"
#include "../memory/lazy_deletion.h"

struct StringValue { std::string data; };
struct ListValue   { std::vector<std::string> items; };

// Stream entry: ID -> map of field-value pairs
struct StreamEntry {
  std::string id;
  std::map<std::string, std::string> fields;
};

struct StreamValue {
  std::vector<StreamEntry> entries;
};

// Hash: field -> value mapping
struct HashValue {
  std::unordered_map<std::string, std::string> fields;
};

// Set: unordered collection of unique strings
struct SetValue {
  std::unordered_set<std::string> members;
};

using Value = std::variant<StringValue, ListValue, StreamValue, HashValue, SetValue>;

struct Entry {
  Value value;
  std::optional<std::chrono::steady_clock::time_point> expires_at;
};

// Structure to track a blocked client waiting for a list
struct BlockedClient {
  std::string key;
  int client_fd;
  std::chrono::steady_clock::time_point blocked_at;
  std::condition_variable* cv;
  bool* woken;
  std::string* result_key;
  std::string* result_value;
};

class DB {
public:
  DB();  // Constructor to initialize memory management
  ~DB(); // Destructor to clean up
  
  // strings
  void set(const std::string& key, const std::string& val,
           std::optional<std::chrono::milliseconds> px);
  std::optional<std::string> get(const std::string& key);

  // lists
  long long rpush(const std::string& key, const std::vector<std::string>& elements);
  long long lpush(const std::string& key, const std::vector<std::string>& elements);
  std::vector<std::string> lrange(const std::string& key, long long start, long long stop);
  long long llen(const std::string& key);
  std::vector<std::string> lpop(const std::string& key, long long count = 1);
  
  // blocking operations
  std::optional<std::pair<std::string, std::string>> blpop(const std::string& key, int timeout_sec);
  
  // streams
  std::string xadd(const std::string& key, const std::string& id, 
                   const std::vector<std::pair<std::string, std::string>>& fields);
  
  // hashes
  long long hset(const std::string& key, const std::string& field, const std::string& value);
  std::optional<std::string> hget(const std::string& key, const std::string& field);
  std::vector<std::string> hgetall(const std::string& key);
  long long hdel(const std::string& key, const std::vector<std::string>& fields);
  bool hexists(const std::string& key, const std::string& field);
  long long hlen(const std::string& key);
  
  // sets
  long long sadd(const std::string& key, const std::vector<std::string>& members);
  std::vector<std::string> smembers(const std::string& key);
  bool sismember(const std::string& key, const std::string& member);
  long long srem(const std::string& key, const std::vector<std::string>& members);
  long long scard(const std::string& key);
  std::vector<std::string> sinter(const std::vector<std::string>& keys);
  
  // key operations
  long long del(const std::vector<std::string>& keys);
  bool exists(const std::string& key);
  
  // pub/sub
  long long publish(const std::string& channel, const std::string& message);
  void subscribe(int client_fd, const std::string& channel);
  void unsubscribe(int client_fd, const std::string& channel);
  void psubscribe(int client_fd, const std::string& pattern);
  void punsubscribe(int client_fd, const std::string& pattern);
  std::vector<std::string> get_subscriptions(int client_fd);
  std::vector<std::string> get_pattern_subscriptions(int client_fd);
  void cleanup_client_subscriptions(int client_fd);
  
  // type inspection
  std::string type(const std::string& key);
  
  // memory management
  void set_max_memory(size_t bytes);
  void set_eviction_policy(const std::string& policy);
  std::string get_memory_stats() const;
  size_t get_memory_usage(const std::string& key) const;
  memory::MemoryManager& get_memory_manager() { return memory_manager_; }
  memory::LazyDeletion& get_lazy_deletion() { return lazy_deletion_; }

private:
  bool expired_unlocked(const Entry& e,
                        std::chrono::steady_clock::time_point now) const;
  void notify_blocked_clients(const std::string& key);
  bool pattern_match(const std::string& pattern, const std::string& channel) const;

  std::unordered_map<std::string, Entry> m_;
  mutable std::mutex mu_;
  
  // For blocking operations
  std::unordered_map<std::string, std::deque<BlockedClient*>> blocked_clients_;
  std::mutex block_mu_;
  
  // For pub/sub
  // channel -> set of client fds subscribed to it
  std::unordered_map<std::string, std::unordered_set<int>> channel_subscribers_;
  // pattern -> set of client fds subscribed to it
  std::unordered_map<std::string, std::unordered_set<int>> pattern_subscribers_;
  // client_fd -> set of channels it's subscribed to
  std::unordered_map<int, std::unordered_set<std::string>> client_channels_;
  // client_fd -> set of patterns it's subscribed to
  std::unordered_map<int, std::unordered_set<std::string>> client_patterns_;
  std::mutex pubsub_mu_;
  
  // Memory management
  memory::MemoryManager memory_manager_;
  memory::LazyDeletion lazy_deletion_;
  
  // Helper methods for memory
  void track_key_memory(const std::string& key);
  bool try_evict_if_needed();
  size_t calculate_value_size(const Value& value) const;
};
