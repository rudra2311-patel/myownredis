#include "db.h"

void DB::set(const std::string& key, const std::string& val,
             std::optional<std::chrono::milliseconds> px) {
  std::lock_guard<std::mutex> lk(mu_);
  
  // Estimate size of new value
  size_t new_value_size = memory::MemoryManager::estimate_string_size(val);
  
  // Check if we need to evict BEFORE adding
  size_t current_mem = memory_manager_.get_used_memory();
  size_t max_mem = memory_manager_.get_max_memory();
  
  if (max_mem > 0 && current_mem + new_value_size > max_mem) {
    // Need to evict
    while (current_mem + new_value_size > max_mem) {
      if (!try_evict_if_needed()) {
        // Cannot evict (noeviction policy or no candidates)
        return; // Fail silently
      }
      current_mem = memory_manager_.get_used_memory();
      
      // Safety: don't evict too many times
      if (m_.empty()) break;
    }
  }
  
  Entry e;
  e.value = StringValue{val};
  if (px && px->count() >= 0)
    e.expires_at = std::chrono::steady_clock::now() + *px;
  else
    e.expires_at.reset();
  m_[key] = std::move(e);
  
  // Track memory usage AFTER insertion
  track_key_memory(key);
  memory_manager_.update_access(key);
}

std::optional<std::string> DB::get(const std::string& key) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = m_.find(key);
  if (it == m_.end()) return std::nullopt;
  auto now = std::chrono::steady_clock::now();
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return std::nullopt;
  }
  if (auto p = std::get_if<StringValue>(&it->second.value))
    return p->data;
  // wrong type for GET -> keep simple: return nil
  return std::nullopt;
}

std::string DB::type(const std::string& key) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    return "none";
  }
  
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return "none";
  }
  
  if (std::holds_alternative<StringValue>(it->second.value)) {
    return "string";
  } else if (std::holds_alternative<ListValue>(it->second.value)) {
    return "list";
  } else if (std::holds_alternative<StreamValue>(it->second.value)) {
    return "stream";
  } else if (std::holds_alternative<HashValue>(it->second.value)) {
    return "hash";
  } else if (std::holds_alternative<SetValue>(it->second.value)) {
    return "set";
  }
  
  return "none";
}
