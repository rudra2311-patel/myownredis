#include "db.h"

long long DB::del(const std::vector<std::string>& keys) {
  std::lock_guard<std::mutex> lk(mu_);
  long long deleted = 0;
  
  for (const auto& key : keys) {
    deleted += m_.erase(key);
  }
  
  return deleted;
}

bool DB::exists(const std::string& key) {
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
  
  return true;
}
