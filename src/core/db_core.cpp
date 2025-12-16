#include "db.h"

// Constructor and Destructor
DB::DB() {
  // Start lazy deletion background worker
  lazy_deletion_.start();
}

DB::~DB() {
  // Stop lazy deletion worker
  lazy_deletion_.stop();
}

// Helper functions
bool DB::expired_unlocked(const Entry& e,
                          std::chrono::steady_clock::time_point now) const {
  return e.expires_at && now >= *e.expires_at;
}
