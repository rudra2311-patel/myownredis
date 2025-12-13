#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <any>

namespace memory {

// Lazy deletion task - uses std::any to hold any value type
struct DeletionTask {
  std::string key;
  std::any value;  // Can hold any type
  size_t estimated_size;
};

// Lazy deletion manager - handles background deletion of large keys
class LazyDeletion {
public:
  LazyDeletion();
  ~LazyDeletion();

  // Start/stop background worker
  void start();
  void stop();

  // Schedule a key for lazy deletion (template to accept any value type)
  template<typename T>
  void schedule_deletion(const std::string& key, T&& value, size_t estimated_size) {
    {
      std::lock_guard<std::mutex> lk(queue_mu_);
      deletion_queue_.push_back({key, std::any(std::forward<T>(value)), estimated_size});
    }
    queue_cv_.notify_one();
  }
  
  // Check if a key should be deleted lazily (based on size threshold)
  bool should_delete_lazily(size_t key_size) const;
  
  // Statistics
  size_t get_pending_deletions() const;
  size_t get_total_deleted() const { return total_deleted_.load(); }

  // Configuration
  void set_threshold(size_t bytes) { lazy_threshold_ = bytes; }
  size_t get_threshold() const { return lazy_threshold_; }

private:
  // Background worker thread
  void worker_thread();
  void process_deletion(const DeletionTask& task);

  // Configuration
  size_t lazy_threshold_;  // Minimum size for lazy deletion (default: 64KB)

  // Task queue
  mutable std::mutex queue_mu_;  // Mutable for const methods
  std::condition_variable queue_cv_;
  std::deque<DeletionTask> deletion_queue_;

  // Worker thread
  std::thread worker_;
  std::atomic<bool> running_;

  // Statistics
  std::atomic<size_t> total_deleted_;
};

} // namespace memory
