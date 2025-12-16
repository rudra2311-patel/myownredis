#include "db.h"

long long DB::rpush(const std::string& key, const std::vector<std::string>& elements) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    // create new list with elements
    Entry e;
    e.value = ListValue{elements};
    m_[key] = std::move(e);
    notify_blocked_clients(key);
    return static_cast<long long>(elements.size());
  }
  
  if (expired_unlocked(it->second, now)) {
    // expired → treat as non-existent and create a new list
    Entry e;
    e.value = ListValue{elements};
    m_.erase(it);
    m_[key] = std::move(e);
    notify_blocked_clients(key);
    return static_cast<long long>(elements.size());
  }
  
  // Append to existing list
  if (auto p = std::get_if<ListValue>(&m_[key].value)) {
    for (const auto& elem : elements) {
      p->items.push_back(elem);
    }
    notify_blocked_clients(key);
    return static_cast<long long>(p->items.size());
  }
  
  // wrong type: recreate as list
  Entry e;
  e.value = ListValue{elements};
  m_[key] = std::move(e);
  notify_blocked_clients(key);
  return static_cast<long long>(elements.size());
}

long long DB::lpush(const std::string& key, const std::vector<std::string>& elements) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  if (it == m_.end()) {
    // create new list - insert elements one by one at position 0
    Entry e;
    e.value = ListValue{{}};
    m_[key] = std::move(e);
    it = m_.find(key);
  } else if (expired_unlocked(it->second, now)) {
    // expired → treat as non-existent and create a new list
    Entry e;
    e.value = ListValue{{}};
    m_.erase(it);
    m_[key] = std::move(e);
    it = m_.find(key);
  }
  
  // Insert/prepend to the list
  if (auto p = std::get_if<ListValue>(&m_[key].value)) {
    // Insert each element at position 0, processing left to right
    // This means the rightmost element ends up at position 0
    for (const auto& elem : elements) {
      p->items.insert(p->items.begin(), elem);
    }
    notify_blocked_clients(key);
    return static_cast<long long>(p->items.size());
  }
  
  // wrong type: recreate as list
  Entry e;
  e.value = ListValue{{}};
  m_[key] = std::move(e);
  if (auto p = std::get_if<ListValue>(&m_[key].value)) {
    for (const auto& elem : elements) {
      p->items.insert(p->items.begin(), elem);
    }
    notify_blocked_clients(key);
    return static_cast<long long>(p->items.size());
  }
  
  return static_cast<long long>(elements.size());
}

std::vector<std::string> DB::lpop(const std::string& key, long long count) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  // Return empty if key doesn't exist
  if (it == m_.end()) {
    return {};
  }
  
  // Return empty if expired
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return {};
  }
  
  // Return empty if wrong type
  auto p = std::get_if<ListValue>(&it->second.value);
  if (!p) {
    return {};
  }
  
  // Determine how many elements to remove
  long long actual_count = std::min(count, static_cast<long long>(p->items.size()));
  if (actual_count <= 0) {
    return {};
  }
  
  // Extract the first 'actual_count' elements
  std::vector<std::string> result(p->items.begin(), p->items.begin() + actual_count);
  
  // Remove them from the list
  p->items.erase(p->items.begin(), p->items.begin() + actual_count);
  
  // If list is now empty, remove the key
  if (p->items.empty()) {
    m_.erase(it);
  }
  
  return result;
}

std::vector<std::string> DB::lrange(const std::string& key, long long start, long long stop) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  // Return empty array if key doesn't exist
  if (it == m_.end()) {
    return {};
  }
  
  // Return empty if expired
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return {};
  }
  
  // Return empty if wrong type
  auto p = std::get_if<ListValue>(&it->second.value);
  if (!p) {
    return {};
  }
  
  const auto& items = p->items;
  long long len = static_cast<long long>(items.size());
  
  // Handle negative indexes
  if (start < 0) {
    start = len + start;
    if (start < 0) start = 0;  // out of range negative becomes 0
  }
  if (stop < 0) {
    stop = len + stop;
    if (stop < 0) stop = 0;  // out of range negative becomes 0
  }
  
  // Clamp to valid range
  if (start > len - 1) return {};  // start beyond list
  if (stop > len - 1) stop = len - 1;
  if (start > stop) return {};  // invalid range
  
  // Extract the range (inclusive on both ends)
  std::vector<std::string> result;
  for (long long i = start; i <= stop; ++i) {
    result.push_back(items[static_cast<size_t>(i)]);
  }
  
  return result;
}

long long DB::llen(const std::string& key) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  // Return 0 if key doesn't exist
  if (it == m_.end()) {
    return 0;
  }
  
  // Return 0 if expired
  if (expired_unlocked(it->second, now)) {
    m_.erase(it);
    return 0;
  }
  
  // Return length if it's a list, 0 otherwise
  if (auto p = std::get_if<ListValue>(&it->second.value)) {
    return static_cast<long long>(p->items.size());
  }
  
  return 0;
}

std::optional<std::pair<std::string, std::string>> DB::blpop(const std::string& key, int timeout_sec) {
  std::unique_lock<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  // Check if element already exists
  if (it != m_.end() && !expired_unlocked(it->second, now)) {
    if (auto p = std::get_if<ListValue>(&it->second.value)) {
      if (!p->items.empty()) {
        // Pop the first element immediately
        std::string val = p->items.front();
        p->items.erase(p->items.begin());
        
        // Remove key if list is empty
        if (p->items.empty()) {
          m_.erase(it);
        }
        
        return std::make_pair(key, val);
      }
    }
  }
  
  // No element available, need to block
  // For timeout_sec == 0, block indefinitely
  std::condition_variable cv;
  bool woken = false;
  std::string result_key;
  std::string result_value;
  
  BlockedClient bc;
  bc.key = key;
  bc.client_fd = 0; // Not used in this implementation
  bc.blocked_at = now;
  bc.cv = &cv;
  bc.woken = &woken;
  bc.result_key = &result_key;
  bc.result_value = &result_value;
  
  {
    std::lock_guard<std::mutex> block_lk(block_mu_);
    blocked_clients_[key].push_back(&bc);
  }
  
  // Wait for notification (timeout_sec == 0 means wait indefinitely)
  if (timeout_sec == 0) {
    cv.wait(lk, [&woken] { return woken; });
  } else {
    auto timeout = std::chrono::seconds(timeout_sec);
    if (!cv.wait_for(lk, timeout, [&woken] { return woken; })) {
      // Timeout reached, remove from blocked list
      std::lock_guard<std::mutex> block_lk(block_mu_);
      auto& queue = blocked_clients_[key];
      queue.erase(std::remove_if(queue.begin(), queue.end(),
                                  [&bc](BlockedClient* b) { return b == &bc; }),
                  queue.end());
      if (queue.empty()) {
        blocked_clients_.erase(key);
      }
      return std::nullopt;
    }
  }
  
  // We were woken up with a result
  if (!result_key.empty()) {
    return std::make_pair(result_key, result_value);
  }
  
  return std::nullopt;
}

void DB::notify_blocked_clients(const std::string& key) {
  std::lock_guard<std::mutex> block_lk(block_mu_);
  auto it = blocked_clients_.find(key);
  if (it == blocked_clients_.end() || it->second.empty()) {
    return;
  }
  
  // Get the first (oldest) blocked client for this key
  BlockedClient* bc = it->second.front();
  it->second.pop_front();
  
  if (it->second.empty()) {
    blocked_clients_.erase(it);
  }
  
  // Try to pop an element for this client
  auto entry_it = m_.find(key);
  if (entry_it != m_.end()) {
    if (auto p = std::get_if<ListValue>(&entry_it->second.value)) {
      if (!p->items.empty()) {
        // Pop the element
        *bc->result_key = key;
        *bc->result_value = p->items.front();
        p->items.erase(p->items.begin());
        
        // Remove key if list is empty
        if (p->items.empty()) {
          m_.erase(entry_it);
        }
        
        // Wake up the client
        *bc->woken = true;
        bc->cv->notify_one();
      }
    }
  }
}
