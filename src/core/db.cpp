#include "db.h"
#include <sys/socket.h>

DB::DB() {
  // Start lazy deletion background worker
  lazy_deletion_.start();
}

DB::~DB() {
  // Stop lazy deletion worker
  lazy_deletion_.stop();
}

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

std::string DB::xadd(const std::string& key, const std::string& id,
                     const std::vector<std::pair<std::string, std::string>>& fields) {
  std::lock_guard<std::mutex> lk(mu_);
  auto now = std::chrono::steady_clock::now();
  auto it = m_.find(key);
  
  // Create stream entry
  StreamEntry entry;
  entry.id = id;
  for (const auto& field : fields) {
    entry.fields[field.first] = field.second;
  }
  
  if (it == m_.end()) {
    // Create new stream
    Entry e;
    StreamValue sv;
    sv.entries.push_back(entry);
    e.value = sv;
    m_[key] = std::move(e);
    return id;
  }
  
  if (expired_unlocked(it->second, now)) {
    // Expired, create new stream
    Entry e;
    StreamValue sv;
    sv.entries.push_back(entry);
    e.value = sv;
    m_.erase(it);
    m_[key] = std::move(e);
    return id;
  }
  
  // Append to existing stream
  if (auto p = std::get_if<StreamValue>(&m_[key].value)) {
    p->entries.push_back(entry);
    return id;
  }
  
  // Wrong type: replace with stream
  Entry e;
  StreamValue sv;
  sv.entries.push_back(entry);
  e.value = sv;
  m_[key] = std::move(e);
  return id;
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

// Hash operations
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

// Set operations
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

// Key operations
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

// Pub/Sub operations
long long DB::publish(const std::string& channel, const std::string& message) {
  std::lock_guard<std::mutex> lk(pubsub_mu_);
  long long recipients = 0;
  
  // Send to exact channel subscribers
  auto it = channel_subscribers_.find(channel);
  if (it != channel_subscribers_.end()) {
    for (int client_fd : it->second) {
      // Format: *3\r\n$7\r\nmessage\r\n$<channel_len>\r\n<channel>\r\n$<msg_len>\r\n<message>\r\n
      std::string response = "*3\r\n$7\r\nmessage\r\n";
      response += "$" + std::to_string(channel.size()) + "\r\n" + channel + "\r\n";
      response += "$" + std::to_string(message.size()) + "\r\n" + message + "\r\n";
      ::send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
      recipients++;
    }
  }
  
  // Send to pattern subscribers
  for (const auto& [pattern, subscribers] : pattern_subscribers_) {
    if (pattern_match(pattern, channel)) {
      for (int client_fd : subscribers) {
        // Format: *4\r\n$8\r\npmessage\r\n$<pattern_len>\r\n<pattern>\r\n$<channel_len>\r\n<channel>\r\n$<msg_len>\r\n<message>\r\n
        std::string response = "*4\r\n$8\r\npmessage\r\n";
        response += "$" + std::to_string(pattern.size()) + "\r\n" + pattern + "\r\n";
        response += "$" + std::to_string(channel.size()) + "\r\n" + channel + "\r\n";
        response += "$" + std::to_string(message.size()) + "\r\n" + message + "\r\n";
        ::send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
        recipients++;
      }
    }
  }
  
  return recipients;
}

void DB::subscribe(int client_fd, const std::string& channel) {
  std::lock_guard<std::mutex> lk(pubsub_mu_);
  channel_subscribers_[channel].insert(client_fd);
  client_channels_[client_fd].insert(channel);
}

void DB::unsubscribe(int client_fd, const std::string& channel) {
  std::lock_guard<std::mutex> lk(pubsub_mu_);
  
  auto it = channel_subscribers_.find(channel);
  if (it != channel_subscribers_.end()) {
    it->second.erase(client_fd);
    if (it->second.empty()) {
      channel_subscribers_.erase(it);
    }
  }
  
  auto it2 = client_channels_.find(client_fd);
  if (it2 != client_channels_.end()) {
    it2->second.erase(channel);
    if (it2->second.empty()) {
      client_channels_.erase(it2);
    }
  }
}

void DB::psubscribe(int client_fd, const std::string& pattern) {
  std::lock_guard<std::mutex> lk(pubsub_mu_);
  pattern_subscribers_[pattern].insert(client_fd);
  client_patterns_[client_fd].insert(pattern);
}

void DB::punsubscribe(int client_fd, const std::string& pattern) {
  std::lock_guard<std::mutex> lk(pubsub_mu_);
  
  auto it = pattern_subscribers_.find(pattern);
  if (it != pattern_subscribers_.end()) {
    it->second.erase(client_fd);
    if (it->second.empty()) {
      pattern_subscribers_.erase(it);
    }
  }
  
  auto it2 = client_patterns_.find(client_fd);
  if (it2 != client_patterns_.end()) {
    it2->second.erase(pattern);
    if (it2->second.empty()) {
      client_patterns_.erase(it2);
    }
  }
}

std::vector<std::string> DB::get_subscriptions(int client_fd) {
  std::lock_guard<std::mutex> lk(pubsub_mu_);
  auto it = client_channels_.find(client_fd);
  if (it != client_channels_.end()) {
    return std::vector<std::string>(it->second.begin(), it->second.end());
  }
  return {};
}

std::vector<std::string> DB::get_pattern_subscriptions(int client_fd) {
  std::lock_guard<std::mutex> lk(pubsub_mu_);
  auto it = client_patterns_.find(client_fd);
  if (it != client_patterns_.end()) {
    return std::vector<std::string>(it->second.begin(), it->second.end());
  }
  return {};
}

void DB::cleanup_client_subscriptions(int client_fd) {
  std::lock_guard<std::mutex> lk(pubsub_mu_);
  
  // Remove from all channels
  auto it = client_channels_.find(client_fd);
  if (it != client_channels_.end()) {
    for (const auto& channel : it->second) {
      auto ch_it = channel_subscribers_.find(channel);
      if (ch_it != channel_subscribers_.end()) {
        ch_it->second.erase(client_fd);
        if (ch_it->second.empty()) {
          channel_subscribers_.erase(ch_it);
        }
      }
    }
    client_channels_.erase(it);
  }
  
  // Remove from all patterns
  auto it2 = client_patterns_.find(client_fd);
  if (it2 != client_patterns_.end()) {
    for (const auto& pattern : it2->second) {
      auto pat_it = pattern_subscribers_.find(pattern);
      if (pat_it != pattern_subscribers_.end()) {
        pat_it->second.erase(client_fd);
        if (pat_it->second.empty()) {
          pattern_subscribers_.erase(pat_it);
        }
      }
    }
    client_patterns_.erase(it2);
  }
}

bool DB::pattern_match(const std::string& pattern, const std::string& channel) const {
  size_t p = 0, c = 0;
  size_t star_p = std::string::npos, star_c = std::string::npos;
  
  while (c < channel.size()) {
    if (p < pattern.size() && (pattern[p] == channel[c] || pattern[p] == '?')) {
      p++;
      c++;
    } else if (p < pattern.size() && pattern[p] == '*') {
      star_p = p++;
      star_c = c;
    } else if (star_p != std::string::npos) {
      p = star_p + 1;
      c = ++star_c;
    } else {
      return false;
    }
  }
  
  while (p < pattern.size() && pattern[p] == '*') {
    p++;
  }
  
  return p == pattern.size();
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

bool DB::expired_unlocked(const Entry& e,
                          std::chrono::steady_clock::time_point now) const {
  return e.expires_at && now >= *e.expires_at;
}

// Memory management methods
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

