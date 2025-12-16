#include "db.h"

long long DB::sadd(const std::string& key, const std::vector<std::string>& members) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    // Create new set
    Entry e;
    SetValue sv;
    for (const auto& member : members) {
      sv.members.insert(member);
    }
    e.value = sv;
    m_[key] = std::move(e);
    return static_cast<long long>(members.size());
  }
  
  if (expired_unlocked(it->second, now)) {
    // Expired, create new set
    Entry e;
    SetValue sv;
    for (const auto& member : members) {
      sv.members.insert(member);
    }
    e.value = sv;
    m_.erase(it);
    m_[key] = std::move(e);
    return static_cast<long long>(members.size());
  }
  
  // Add to existing set
  if (auto p = std::get_if<SetValue>(&m_[key].value)) {
    long long added = 0;
    for (const auto& member : members) {
      if (p->members.insert(member).second) {
        added++;
      }
    }
    return added;
  }
  
  // Wrong type: replace with set
  Entry e;
  SetValue sv;
  for (const auto& member : members) {
    sv.members.insert(member);
  }
  e.value = sv;
  m_[key] = std::move(e);
  return static_cast<long long>(members.size());
}

std::vector<std::string> DB::smembers(const std::string& key) {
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
  
  if (auto p = std::get_if<SetValue>(&it->second.value)) {
    return std::vector<std::string>(p->members.begin(), p->members.end());
  }
  
  return {};
}

bool DB::sismember(const std::string& key, const std::string& member) {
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
  
  if (auto p = std::get_if<SetValue>(&it->second.value)) {
    return p->members.find(member) != p->members.end();
  }
  
  return false;
}

long long DB::srem(const std::string& key, const std::vector<std::string>& members) {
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
  
  if (auto p = std::get_if<SetValue>(&m_[key].value)) {
    long long removed = 0;
    for (const auto& member : members) {
      removed += p->members.erase(member);
    }
    
    // Remove key if set is now empty
    if (p->members.empty()) {
      m_.erase(it);
    }
    
    return removed;
  }
  
  return 0;
}

long long DB::scard(const std::string& key) {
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
  
  if (auto p = std::get_if<SetValue>(&it->second.value)) {
    return static_cast<long long>(p->members.size());
  }
  
  return 0;
}

std::vector<std::string> DB::sinter(const std::vector<std::string>& keys) {
  if (keys.empty()) {
    return {};
  }
  
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  
  // Get first set
  auto it = m_.find(keys[0]);
  if (it == m_.end() || expired_unlocked(it->second, now)) {
    return {};
  }
  
  auto p = std::get_if<SetValue>(&it->second.value);
  if (!p) {
    return {};
  }
  
  // Start with copy of first set
  std::unordered_set<std::string> result = p->members;
  
  // Intersect with remaining sets
  for (size_t i = 1; i < keys.size(); ++i) {
    auto it2 = m_.find(keys[i]);
    if (it2 == m_.end() || expired_unlocked(it2->second, now)) {
      return {}; // If any set doesn't exist, intersection is empty
    }
    
    auto p2 = std::get_if<SetValue>(&it2->second.value);
    if (!p2) {
      return {};
    }
    
    // Keep only elements that exist in both sets
    std::unordered_set<std::string> temp;
    for (const auto& member : result) {
      if (p2->members.find(member) != p2->members.end()) {
        temp.insert(member);
      }
    }
    result = std::move(temp);
    
    if (result.empty()) {
      return {}; // Early exit if intersection becomes empty
    }
  }
  
  return std::vector<std::string>(result.begin(), result.end());
}
