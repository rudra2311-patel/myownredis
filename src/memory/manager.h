#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace memory {

// Memory usage statistics
struct MemoryStats {
  size_t used_memory;           // Current memory usage in bytes
  size_t peak_memory;           // Peak memory usage
  size_t total_allocated;       // Total allocated over lifetime
  size_t total_freed;           // Total freed over lifetime
  size_t evicted_keys;          // Number of keys evicted
  size_t expired_keys;          // Number of keys expired
  size_t lazy_deletes;          // Number of lazy deletions
  double fragmentation_ratio;   // Fragmentation ratio
};

// Per-key metadata for eviction
struct KeyMetadata {
  size_t memory_usage;                              // Memory used by this key
  std::chrono::steady_clock::time_point last_access; // For LRU
  uint64_t access_count;                            // For LFU
  uint8_t lfu_counter;                              // LFU counter (0-255)
  
  KeyMetadata() 
    : memory_usage(0)
    , last_access(std::chrono::steady_clock::now())
    , access_count(0)
    , lfu_counter(0) {}
};

// Eviction policy types
enum class EvictionPolicy {
  NO_EVICTION,      // Return error when memory limit reached
  ALLKEYS_LRU,      // Evict least recently used keys
  ALLKEYS_LFU,      // Evict least frequently used keys
  VOLATILE_LRU,     // Evict LRU keys with expiration set
  VOLATILE_LFU,     // Evict LFU keys with expiration set
  ALLKEYS_RANDOM,   // Evict random keys
  VOLATILE_RANDOM,  // Evict random keys with expiration
  VOLATILE_TTL      // Evict keys with nearest TTL
};

// Memory manager class
class MemoryManager {
public:
  MemoryManager();
  ~MemoryManager() = default;

  // Configuration
  void set_max_memory(size_t bytes);
  void set_eviction_policy(EvictionPolicy policy);
  size_t get_max_memory() const { return max_memory_; }
  EvictionPolicy get_eviction_policy() const { return eviction_policy_; }

  // Memory tracking
  void track_allocation(const std::string& key, size_t bytes);
  void track_deallocation(const std::string& key);
  void update_access(const std::string& key); // Update LRU/LFU metadata
  size_t get_used_memory() const { return used_memory_.load(); }
  size_t estimate_key_memory(const std::string& key) const;

  // Memory enforcement
  bool should_evict() const;
  std::optional<std::string> select_eviction_candidate(
    const std::unordered_map<std::string, bool>& keys_with_ttl);
  
  // Statistics
  MemoryStats get_stats() const;
  void record_eviction() { evicted_keys_++; }
  void record_expiration() { expired_keys_++; }
  void record_lazy_delete() { lazy_deletes_++; }

  // Memory estimation helpers
  static size_t estimate_string_size(const std::string& str);
  static size_t estimate_list_size(size_t element_count, size_t avg_element_size);
  static size_t estimate_hash_size(size_t field_count, size_t avg_key_size, size_t avg_val_size);
  static size_t estimate_set_size(size_t member_count, size_t avg_member_size);
  static size_t estimate_stream_size(size_t entry_count);

private:
  // Configuration
  size_t max_memory_;                    // Maximum memory limit (0 = unlimited)
  EvictionPolicy eviction_policy_;       // Eviction policy

  // Memory tracking
  std::atomic<size_t> used_memory_;      // Current memory usage
  std::atomic<size_t> peak_memory_;      // Peak memory usage
  std::atomic<size_t> total_allocated_;  // Total allocated
  std::atomic<size_t> total_freed_;      // Total freed

  // Eviction statistics
  std::atomic<uint64_t> evicted_keys_;   // Keys evicted
  std::atomic<uint64_t> expired_keys_;   // Keys expired
  std::atomic<uint64_t> lazy_deletes_;   // Lazy deletions

  // Per-key metadata
  mutable std::mutex metadata_mu_;
  std::unordered_map<std::string, KeyMetadata> key_metadata_;

  // Helper methods
  void update_lru(const std::string& key);
  void update_lfu(const std::string& key);
  std::optional<std::string> evict_lru(const std::unordered_map<std::string, bool>& keys_with_ttl, bool volatile_only);
  std::optional<std::string> evict_lfu(const std::unordered_map<std::string, bool>& keys_with_ttl, bool volatile_only);
  std::optional<std::string> evict_random(const std::unordered_map<std::string, bool>& keys_with_ttl, bool volatile_only);
  std::optional<std::string> evict_ttl(const std::unordered_map<std::string, bool>& keys_with_ttl);
};

} // namespace memory
