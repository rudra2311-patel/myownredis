#include "db.h"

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
