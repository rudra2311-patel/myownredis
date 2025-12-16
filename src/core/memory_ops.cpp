#include "db.h"

void DB::set_max_memory(size_t bytes) {
  memory_manager_.set_max_memory(bytes);
}

void DB::set_eviction_policy(const std::string& policy_str) {
  using namespace memory;
  EvictionPolicy policy = EvictionPolicy::NO_EVICTION;
  
  if (policy_str == "noeviction") policy = EvictionPolicy::NO_EVICTION;
  else if (policy_str == "allkeys-lru") policy = EvictionPolicy::ALLKEYS_LRU;
  else if (policy_str == "allkeys-lfu") policy = EvictionPolicy::ALLKEYS_LFU;
  else if (policy_str == "volatile-lru") policy = EvictionPolicy::VOLATILE_LRU;
  else if (policy_str == "volatile-lfu") policy = EvictionPolicy::VOLATILE_LFU;
  else if (policy_str == "allkeys-random") policy = EvictionPolicy::ALLKEYS_RANDOM;
  else if (policy_str == "volatile-random") policy = EvictionPolicy::VOLATILE_RANDOM;
  else if (policy_str == "volatile-ttl") policy = EvictionPolicy::VOLATILE_TTL;
  
  memory_manager_.set_eviction_policy(policy);
}

std::string DB::get_memory_stats() const {
  auto stats = memory_manager_.get_stats();
  
  std::string result;
  result += "used_memory:" + std::to_string(stats.used_memory) + "\r\n";
  result += "used_memory_human:" + std::to_string(stats.used_memory / 1024) + "K\r\n";
  result += "used_memory_peak:" + std::to_string(stats.peak_memory) + "\r\n";
  result += "used_memory_peak_human:" + std::to_string(stats.peak_memory / 1024) + "K\r\n";
  result += "total_allocated:" + std::to_string(stats.total_allocated) + "\r\n";
  result += "total_freed:" + std::to_string(stats.total_freed) + "\r\n";
  result += "mem_fragmentation_ratio:" + std::to_string(stats.fragmentation_ratio) + "\r\n";
  result += "evicted_keys:" + std::to_string(stats.evicted_keys) + "\r\n";
  result += "expired_keys:" + std::to_string(stats.expired_keys) + "\r\n";
  result += "lazy_free_pending_objects:" + std::to_string(lazy_deletion_.get_pending_deletions()) + "\r\n";
  result += "lazyfree_objects:" + std::to_string(stats.lazy_deletes) + "\r\n";
  result += "maxmemory:" + std::to_string(memory_manager_.get_max_memory()) + "\r\n";
  
  return result;
}

size_t DB::get_memory_usage(const std::string& key) const {
  return memory_manager_.estimate_key_memory(key);
}

void DB::track_key_memory(const std::string& key) {
  auto it = m_.find(key);
  if (it == m_.end()) {
    memory_manager_.track_deallocation(key);
    return;
  }
  
  size_t size = calculate_value_size(it->second.value);
  memory_manager_.track_allocation(key, size);
}

bool DB::try_evict_if_needed() {
  if (!memory_manager_.should_evict()) {
    return true; // No eviction needed
  }
  
  // Build map of keys with TTL
  std::unordered_map<std::string, bool> keys_with_ttl;
  for (const auto& [key, entry] : m_) {
    keys_with_ttl[key] = entry.expires_at.has_value();
  }
  
  // Select eviction candidate
  auto candidate = memory_manager_.select_eviction_candidate(keys_with_ttl);
  if (!candidate) {
    return false; // No candidate found (policy is noeviction or no suitable keys)
  }
  
  // Evict the key
  auto it = m_.find(*candidate);
  if (it != m_.end()) {
    size_t key_size = calculate_value_size(it->second.value);
    
    // Use lazy deletion for large keys
    if (lazy_deletion_.should_delete_lazily(key_size)) {
      Value val = std::move(it->second.value);
      m_.erase(it);
      lazy_deletion_.schedule_deletion(*candidate, std::move(val), key_size);
      memory_manager_.record_lazy_delete();
    } else {
      m_.erase(it);
    }
    
    memory_manager_.track_deallocation(*candidate);
    memory_manager_.record_eviction();
  }
  
  return true;
}

size_t DB::calculate_value_size(const Value& value) const {
  if (auto p = std::get_if<StringValue>(&value)) {
    return memory::MemoryManager::estimate_string_size(p->data);
  }
  else if (auto p = std::get_if<ListValue>(&value)) {
    size_t total = 0;
    for (const auto& item : p->items) {
      total += item.size();
    }
    size_t avg = p->items.empty() ? 0 : total / p->items.size();
    return memory::MemoryManager::estimate_list_size(p->items.size(), avg);
  }
  else if (auto p = std::get_if<HashValue>(&value)) {
    size_t total_keys = 0, total_vals = 0;
    for (const auto& [k, v] : p->fields) {
      total_keys += k.size();
      total_vals += v.size();
    }
    size_t avg_key = p->fields.empty() ? 0 : total_keys / p->fields.size();
    size_t avg_val = p->fields.empty() ? 0 : total_vals / p->fields.size();
    return memory::MemoryManager::estimate_hash_size(p->fields.size(), avg_key, avg_val);
  }
  else if (auto p = std::get_if<SetValue>(&value)) {
    size_t total = 0;
    for (const auto& member : p->members) {
      total += member.size();
    }
    size_t avg = p->members.empty() ? 0 : total / p->members.size();
    return memory::MemoryManager::estimate_set_size(p->members.size(), avg);
  }
  else if (auto p = std::get_if<StreamValue>(&value)) {
    return memory::MemoryManager::estimate_stream_size(p->entries.size());
  }
  
  return 0;
}
