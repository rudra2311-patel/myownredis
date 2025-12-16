#include "db.h"

long long DB::hset(const std::string& key, const std::string& field, const std::string& value) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    // Create new hash
    Entry e;
    HashValue hv;
    hv.fields[field] = value;
    e.value = hv;
    m_[key] = std::move(e);
    return 1; // Field was added
  }
  
  if (expired_unlocked(it->second, now)) {
    // Expired, create new hash
    Entry e;
    HashValue hv;
    hv.fields[field] = value;
    e.value = hv;
    m_.erase(it);
    m_[key] = std::move(e);
    return 1;
  }
  
  // Append/update in existing hash
  if (auto p = std::get_if<HashValue>(&m_[key].value)) {
    bool is_new = p->fields.find(field) == p->fields.end();
    p->fields[field] = value;
    return is_new ? 1 : 0; // 1 if new field, 0 if updated
  }
  
  // Wrong type: replace with hash
  Entry e;
  HashValue hv;
  hv.fields[field] = value;
  e.value = hv;
  m_[key] = std::move(e);
  return 1;
}

std::optional<std::string> DB::hget(const std::string& key, const std::string& field) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    return std::nullopt;
  }
  
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return std::nullopt;
  }
  
  if (auto p = std::get_if<HashValue>(&it->second.value)) {
    auto field_it = p->fields.find(field);
    if (field_it != p->fields.end()) {
      return field_it->second;
    }
  }
  
  return std::nullopt;
}

std::vector<std::string> DB::hgetall(const std::string& key) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    return {};
  }
  
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return {};
  }
  
  if (auto p = std::get_if<HashValue>(&it->second.value)) {
    std::vector<std::string> result;
    for (const auto& [field, value] : p->fields) {
      result.push_back(field);
      result.push_back(value);
    }
    return result;
  }
  
  return {};
}

long long DB::hdel(const std::string& key, const std::vector<std::string>& fields) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    return 0;
  }
  
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return 0;
  }
  
  if (auto p = std::get_if<HashValue>(&m_[key].value)) {
    long long deleted = 0;
    for (const auto& field : fields) {
      deleted += p->fields.erase(field);
    }
    
    // Remove key if hash is now empty
    if (p->fields.empty()) {
      m_.erase(it);
    }
    
    return deleted;
  }
  
  return 0;
}

bool DB::hexists(const std::string& key, const std::string& field) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    return false;
  }
  
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return false;
  }
  
  if (auto p = std::get_if<HashValue>(&it->second.value)) {
    return p->fields.find(field) != p->fields.end();
  }
  
  return false;
}

long long DB::hlen(const std::string& key) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    return 0;
  }
  
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return 0;
  }
  
  if (auto p = std::get_if<HashValue>(&it->second.value)) {
    return static_cast<long long>(p->fields.size());
  }
  
  return 0;
}
