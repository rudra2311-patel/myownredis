# Redis Clone in C++

[![C++20](https://img.shields.io/badge/C++-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![Build](https://img.shields.io/badge/build-passing-brightgreen.svg)](https://github.com/rudra2311-patel/myownredis)
[![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

A lightweight, production-ready Redis implementation in modern C++20. Features 35+ commands, 5 data types, pub/sub messaging, and intelligent memory management.

## ✨ Features

- **5 Data Types** - String, List, Hash, Set, Stream
- **35+ Commands** - Full CRUD operations on all data types
- **Pub/Sub System** - Real-time messaging with wildcard pattern matching
- **Memory Management** - 8 eviction policies (LRU, LFU, Random, TTL)
- **Multi-threaded** - Thread-per-connection TCP server on port 6379
- **RESP Protocol** - Wire-compatible with official Redis clients

## 🚀 Quick Start

### Build
```bash
cd build
cmake ..
make
./myredis  # Server starts on port 6379
```

### Test It Out
```bash
# Run demo to see all features
./final_demo.sh

# Or connect manually
echo -ne '*3\r\n$3\r\nSET\r\n$3\r\nkey\r\n$5\r\nvalue\r\n' | nc localhost 6379
```

## 📖 Supported Commands

**Strings:** `SET`, `GET`, `DEL`, `EXISTS`, `TYPE`, `EXPIRE`, `TTL`

**Lists:** `LPUSH`, `RPUSH`, `LPOP`, `RPOP`, `LRANGE`, `LLEN`, `BLPOP`

**Hashes:** `HSET`, `HGET`, `HGETALL`, `HDEL`, `HEXISTS`, `HLEN`

**Sets:** `SADD`, `SREM`, `SMEMBERS`, `SISMEMBER`, `SCARD`, `SINTER`

**Pub/Sub:** `PUBLISH`, `SUBSCRIBE`, `UNSUBSCRIBE`, `PSUBSCRIBE` (with `*` and `?` wildcards)

**Memory:** `MEMORY STATS`, `MEMORY USAGE`, `CONFIG GET/SET`

## 🧠 Memory Management

Configure memory limits and eviction policies:

```bash
CONFIG SET maxmemory 100000                # Set 100KB limit
CONFIG SET maxmemory-policy allkeys-lru    # Use LRU eviction
MEMORY STATS                               # View statistics
```

**Available Policies:**
- `allkeys-lru` / `allkeys-lfu` - Evict across all keys
- `volatile-lru` / `volatile-lfu` - Evict only keys with TTL
- `allkeys-random` / `volatile-random` - Random eviction
- `volatile-ttl` - Evict keys expiring soonest
- `noeviction` - Return errors when full

## 🏗️ Architecture

Clean modular design with 4 components:

```
src/
├── core/          # Database engine (3000+ LOC)
├── protocol/      # RESP protocol parser  
├── server/        # TCP server & command routing
└── memory/        # Memory tracking & eviction
```

**Tech Stack:** C++20 • CMake • Multi-threading • std::mutex/condition_variable

## 🧪 Testing

Run the included test suites:

```bash
./final_demo.sh        # Comprehensive feature demo
./validate_pubsub.sh   # Pub/Sub tests (7 scenarios)
./test_memory.sh       # Memory management tests
```

## 🎯 Technical Highlights

- **Thread-Safe:** Mutex-protected shared data, no race conditions
- **Blocking Operations:** BLPOP uses condition variables (no busy-waiting)
- **Pattern Matching:** Backtracking algorithm for `*` and `?` wildcards
- **Lazy Deletion:** Background thread deletes large keys (>64KB) asynchronously
- **Wire Protocol:** Fully RESP-compliant, works with redis-cli

## 📝 License

MIT License

## 👨‍💻 Author

**Rudra Patel**  
GitHub: [@rudra2311-patel](https://github.com/rudra2311-patel)

---

⭐ **Star this repo if you found it interesting!**
