#include "lazy_deletion.h"
#include <chrono>
#include <iostream>

namespace memory {

LazyDeletion::LazyDeletion()
  : lazy_threshold_(64 * 1024)  // 64KB default threshold
  , running_(false)
  , total_deleted_(0) {
}

LazyDeletion::~LazyDeletion() {
  stop();
}

void LazyDeletion::start() {
  if (running_.exchange(true)) {
    return; // Already running
  }
  worker_ = std::thread(&LazyDeletion::worker_thread, this);
}

void LazyDeletion::stop() {
  if (!running_.exchange(false)) {
    return; // Already stopped
  }
  
  queue_cv_.notify_one();
  if (worker_.joinable()) {
    worker_.join();
  }
}

bool LazyDeletion::should_delete_lazily(size_t key_size) const {
  return key_size >= lazy_threshold_;
}

size_t LazyDeletion::get_pending_deletions() const {
  std::lock_guard<std::mutex> lk(queue_mu_);
  return deletion_queue_.size();
}

void LazyDeletion::worker_thread() {
  while (running_.load()) {
    DeletionTask task;
    
    {
      std::unique_lock<std::mutex> lk(queue_mu_);
      queue_cv_.wait(lk, [this] {
        return !deletion_queue_.empty() || !running_.load();
      });
      
      if (!running_.load() && deletion_queue_.empty()) {
        break;
      }
      
      if (!deletion_queue_.empty()) {
        task = std::move(deletion_queue_.front());
        deletion_queue_.pop_front();
      } else {
        continue;
      }
    }
    
    // Process deletion outside the lock
    process_deletion(task);
  }
  
  // Process remaining tasks
  std::lock_guard<std::mutex> lk(queue_mu_);
  while (!deletion_queue_.empty()) {
    auto task = std::move(deletion_queue_.front());
    deletion_queue_.pop_front();
    process_deletion(task);
  }
}

void LazyDeletion::process_deletion(const DeletionTask& task) {
  // The value will be destructed here, freeing memory
  // For large collections, this happens in the background
  
  // Simulate gradual deletion for very large structures
  if (task.estimated_size > 1024 * 1024) { // > 1MB
    // Small sleep to avoid hogging CPU
    std::this_thread::sleep_for(std::chrono::microseconds(100));
  }
  
  total_deleted_++;
  
  // Value destructor runs here automatically
}

} // namespace memory
