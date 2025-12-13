#include "manager.h"
#include <algorithm>
#include <deque>
#include <limits>
#include <random>
#include <unordered_set>
#include <unordered_map>

namespace memory {

MemoryManager::MemoryManager()
  : max_memory_(0)  // 0 = unlimited
  , eviction_policy_(EvictionPolicy::NO_EVICTION)
  , used_memory_(0)
  , peak_memory_(0)
  , total_allocated_(0)
  , total_freed_(0)
  , evicted_keys_(0)
  , expired_keys_(0)
  , lazy_deletes_(0) {
}

void MemoryManager::set_max_memory(size_t bytes) {
  max_memory_ = bytes;
}

void MemoryManager::set_eviction_policy(EvictionPolicy policy) {
  eviction_policy_ = policy;
}

void MemoryManager::track_allocation(const std::string& key, size_t bytes) {
  std::lock_guard<std::mutex> lk(metadata_mu_);
  
  // Remove old allocation if exists
  auto it = key_metadata_.find(key);
  if (it != key_metadata_.end()) {
    size_t old_size = it->second.memory_usage;
    used_memory_ -= old_size;
    total_freed_ += old_size;
  }
  
  // Track new allocation
  KeyMetadata meta;
  meta.memory_usage = bytes;
  meta.last_access = std::chrono::steady_clock::now();
  meta.access_count = 1;
  meta.lfu_counter = 1;
  key_metadata_[key] = meta;
  
  used_memory_ += bytes;
  total_allocated_ += bytes;
  
  // Update peak if needed
  size_t current = used_memory_.load();
  size_t peak = peak_memory_.load();
  while (current > peak && !peak_memory_.compare_exchange_weak(peak, current)) {
    peak = peak_memory_.load();
  }
}

void MemoryManager::track_deallocation(const std::string& key) {
  std::lock_guard<std::mutex> lk(metadata_mu_);
  
  auto it = key_metadata_.find(key);
  if (it != key_metadata_.end()) {
    size_t bytes = it->second.memory_usage;
    used_memory_ -= bytes;
    total_freed_ += bytes;
    key_metadata_.erase(it);
  }
}

void MemoryManager::update_access(const std::string& key) {
  std::lock_guard<std::mutex> lk(metadata_mu_);
  
  auto it = key_metadata_.find(key);
  if (it != key_metadata_.end()) {
    it->second.last_access = std::chrono::steady_clock::now();
    it->second.access_count++;
    
    // Update LFU counter with logarithmic increment
    if (it->second.lfu_counter < 255) {
      double r = static_cast<double>(rand()) / RAND_MAX;
      double p = 1.0 / (it->second.lfu_counter * 10.0 + 1.0);
      if (r < p) {
        it->second.lfu_counter++;
      }
    }
  }
}

size_t MemoryManager::estimate_key_memory(const std::string& key) const {
  std::lock_guard<std::mutex> lk(metadata_mu_);
  auto it = key_metadata_.find(key);
  return (it != key_metadata_.end()) ? it->second.memory_usage : 0;
}

bool MemoryManager::should_evict() const {
  if (max_memory_ == 0) return false; // No limit
  return used_memory_.load() > max_memory_;
}

std::optional<std::string> MemoryManager::select_eviction_candidate(
    const std::unordered_map<std::string, bool>& keys_with_ttl) {
  
  switch (eviction_policy_) {
    case EvictionPolicy::NO_EVICTION:
      return std::nullopt;
    
    case EvictionPolicy::ALLKEYS_LRU:
      return evict_lru(keys_with_ttl, false);
    
    case EvictionPolicy::ALLKEYS_LFU:
      return evict_lfu(keys_with_ttl, false);
    
    case EvictionPolicy::VOLATILE_LRU:
      return evict_lru(keys_with_ttl, true);
    
    case EvictionPolicy::VOLATILE_LFU:
      return evict_lfu(keys_with_ttl, true);
    
    case EvictionPolicy::ALLKEYS_RANDOM:
      return evict_random(keys_with_ttl, false);
    
    case EvictionPolicy::VOLATILE_RANDOM:
      return evict_random(keys_with_ttl, true);
    
    case EvictionPolicy::VOLATILE_TTL:
      return evict_ttl(keys_with_ttl);
    
    default:
      return std::nullopt;
  }
}

MemoryStats MemoryManager::get_stats() const {
  MemoryStats stats;
  stats.used_memory = used_memory_.load();
  stats.peak_memory = peak_memory_.load();
  stats.total_allocated = total_allocated_.load();
  stats.total_freed = total_freed_.load();
  stats.evicted_keys = evicted_keys_.load();
  stats.expired_keys = expired_keys_.load();
  stats.lazy_deletes = lazy_deletes_.load();
  
  // Calculate fragmentation ratio
  size_t allocated = stats.total_allocated;
  size_t used = stats.used_memory;
  stats.fragmentation_ratio = (used > 0) ? static_cast<double>(allocated) / used : 1.0;
  
  return stats;
}

// Memory estimation helpers
size_t MemoryManager::estimate_string_size(const std::string& str) {
  return sizeof(std::string) + str.capacity();
}

size_t MemoryManager::estimate_list_size(size_t element_count, size_t avg_element_size) {
  // deque overhead + elements
  return sizeof(std::deque<std::string>) + element_count * (sizeof(std::string) + avg_element_size);
}

size_t MemoryManager::estimate_hash_size(size_t field_count, size_t avg_key_size, size_t avg_val_size) {
  // unordered_map overhead + entries
  return sizeof(std::unordered_map<std::string, std::string>) + 
         field_count * (sizeof(std::pair<std::string, std::string>) + avg_key_size + avg_val_size);
}

size_t MemoryManager::estimate_set_size(size_t member_count, size_t avg_member_size) {
  // unordered_set overhead + members
  return sizeof(std::unordered_set<std::string>) + 
         member_count * (sizeof(std::string) + avg_member_size);
}

size_t MemoryManager::estimate_stream_size(size_t entry_count) {
  // Simple estimation: 100 bytes per entry on average
  return sizeof(std::deque<void*>) + entry_count * 100;
}

// Eviction strategies
std::optional<std::string> MemoryManager::evict_lru(
    const std::unordered_map<std::string, bool>& keys_with_ttl, bool volatile_only) {
  
  std::lock_guard<std::mutex> lk(metadata_mu_);
  
  std::string oldest_key;
  auto oldest_time = std::chrono::steady_clock::time_point::max();
  
  for (const auto& [key, meta] : key_metadata_) {
    // Skip if volatile_only and key has no TTL
    if (volatile_only) {
      auto it = keys_with_ttl.find(key);
      if (it == keys_with_ttl.end() || !it->second) continue;
    }
    
    if (meta.last_access < oldest_time) {
      oldest_time = meta.last_access;
      oldest_key = key;
    }
  }
  
  return oldest_key.empty() ? std::nullopt : std::make_optional(oldest_key);
}

std::optional<std::string> MemoryManager::evict_lfu(
    const std::unordered_map<std::string, bool>& keys_with_ttl, bool volatile_only) {
  
  std::lock_guard<std::mutex> lk(metadata_mu_);
  
  std::string least_freq_key;
  uint8_t min_counter = 255;
  
  for (const auto& [key, meta] : key_metadata_) {
    // Skip if volatile_only and key has no TTL
    if (volatile_only) {
      auto it = keys_with_ttl.find(key);
      if (it == keys_with_ttl.end() || !it->second) continue;
    }
    
    if (meta.lfu_counter < min_counter) {
      min_counter = meta.lfu_counter;
      least_freq_key = key;
    }
  }
  
  return least_freq_key.empty() ? std::nullopt : std::make_optional(least_freq_key);
}

std::optional<std::string> MemoryManager::evict_random(
    const std::unordered_map<std::string, bool>& keys_with_ttl, bool volatile_only) {
  
  std::lock_guard<std::mutex> lk(metadata_mu_);
  
  std::vector<std::string> candidates;
  for (const auto& [key, meta] : key_metadata_) {
    if (volatile_only) {
      auto it = keys_with_ttl.find(key);
      if (it == keys_with_ttl.end() || !it->second) continue;
    }
    candidates.push_back(key);
  }
  
  if (candidates.empty()) return std::nullopt;
  
  static std::random_device rd;
  static std::mt19937 gen(rd());
  std::uniform_int_distribution<> dis(0, candidates.size() - 1);
  
  return candidates[dis(gen)];
}

std::optional<std::string> MemoryManager::evict_ttl(
    const std::unordered_map<std::string, bool>& keys_with_ttl) {
  
  // This would need TTL information from the DB
  // For now, just return a random volatile key
  return evict_random(keys_with_ttl, true);
}

} // namespace memory
