#include "db.h"
#include <sys/socket.h>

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
