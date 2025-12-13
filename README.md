# Redis Clone - Production-Grade In-Memory Data Store

[![C++20](https://img.shields.io/badge/C++-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![Build](https://img.shields.io/badge/build-passing-brightgreen.svg)](https://github.com/rudra2311-patel/myownredis)
[![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

A fully functional Redis clone implemented in C++20 with **35+ commands**, **5 data types**, **Pub/Sub messaging**, and **production-ready memory management**.

## 🚀 Features

### Core Functionality
- ✅ **5 Data Types**: String, List, Hash, Set, Stream
- ✅ **35+ Redis Commands**: SET, GET, LPUSH, HSET, SADD, and more
- ✅ **RESP Protocol**: Wire-compatible with Redis clients
- ✅ **Multi-threaded**: Thread-per-connection TCP server
- ✅ **Thread-Safe**: Mutex locks and condition variables

### Advanced Features
- ✅ **Pub/Sub Messaging**: Real-time event broadcasting with pattern matching (`*` and `?` wildcards)
- ✅ **Memory Management**: LRU/LFU eviction, maxmemory limits, lazy deletion
- ✅ **Blocking Operations**: BLPOP with FIFO ordering
- ✅ **Key Expiration**: TTL support with automatic cleanup

## 📊 Quick Stats

| Metric | Value |
|--------|-------|
| Commands | 35+ |
| Data Types | 5 |
| Eviction Policies | 8 |
| Lines of Code | 3000+ |
| Test Scripts | 8 |
| Architecture Modules | 4 |

## 🏗️ Architecture

```
src/
├── core/          # Database logic (db.h, db.cpp)
├── protocol/      # RESP protocol parser (resp.h, resp.cpp)
├── server/        # TCP server & command handler
├── memory/        # Memory management & eviction
└── main.cpp       # Entry point
```

## 🔧 Building & Running

### Prerequisites
- C++20 compiler (GCC 10+ or Clang 10+)
- CMake 3.20+
- Linux/Unix environment

### Build
```bash
cd build
cmake ..
make
```

### Run Server
```bash
./myredis
# Server starts on port 6379
```

### Test
```bash
# Run comprehensive demo
../final_demo.sh

# Test pub/sub
../validate_pubsub.sh

# Test memory management
../test_memory.sh
```

## 📖 Command Reference

### String Operations
```bash
SET key value [PX milliseconds]
GET key
DEL key [key ...]
EXISTS key
```

### List Operations
```bash
LPUSH key element [element ...]
RPUSH key element [element ...]
LPOP key [count]
LRANGE key start stop
LLEN key
BLPOP key timeout  # Blocking pop
```

### Hash Operations
```bash
HSET key field value
HGET key field
HGETALL key
HDEL key field [field ...]
HEXISTS key field
HLEN key
```

### Set Operations
```bash
SADD key member [member ...]
SMEMBERS key
SISMEMBER key member
SREM key member [member ...]
SCARD key
SINTER key [key ...]
```

### Pub/Sub
```bash
PUBLISH channel message
SUBSCRIBE channel [channel ...]
UNSUBSCRIBE [channel ...]
PSUBSCRIBE pattern [pattern ...]  # Wildcards: news.*, h?llo
PUNSUBSCRIBE [pattern ...]
```

### Memory Management
```bash
MEMORY STATS         # Show memory statistics
MEMORY USAGE key     # Memory used by key
CONFIG SET maxmemory 100000
CONFIG SET maxmemory-policy allkeys-lru
```

## 🎯 Eviction Policies

- `noeviction` - Return error when memory full
- `allkeys-lru` - Evict least recently used keys
- `allkeys-lfu` - Evict least frequently used keys
- `volatile-lru` - LRU among keys with TTL
- `volatile-lfu` - LFU among keys with TTL
- `allkeys-random` - Random eviction
- `volatile-random` - Random among keys with TTL
- `volatile-ttl` - Evict keys with nearest TTL

## 💻 Example Usage

```bash
# Using netcat
echo -ne '*3\r\n$3\r\nSET\r\n$5\r\nmykey\r\n$7\r\nmyvalue\r\n' | nc localhost 6379
# Response: +OK

echo -ne '*2\r\n$3\r\nGET\r\n$5\r\nmykey\r\n' | nc localhost 6379
# Response: $7\r\nmyvalue\r\n

# Or use the demo script
./final_demo.sh
```

## 🧪 Testing

8 comprehensive test scripts included:
- `final_demo.sh` - Full feature demonstration
- `validate_pubsub.sh` - Pub/Sub validation (7 tests)
- `test_memory.sh` - Memory management tests
- `demo_pubsub.sh` - Interactive pub/sub demo
- Plus 4 more specialized tests

```bash
# Run all tests
./final_demo.sh && ./validate_pubsub.sh && ./test_memory.sh
```

## 🎓 Technical Highlights

### Concurrency
- **Multi-threading**: Each client connection runs in separate thread
- **Thread Safety**: All shared data protected by `std::mutex`
- **Blocking Operations**: `std::condition_variable` for BLPOP (no busy-waiting)
- **FIFO Ordering**: Blocked clients served in arrival order

### Memory Management
- **Tracking**: Per-key memory usage estimation
- **Eviction**: 8 policies including LRU and LFU
- **Lazy Deletion**: Background thread for large keys (> 64KB)
- **Monitoring**: Real-time memory stats and fragmentation ratio

### Pattern Matching
- **Wildcards**: `*` (any chars) and `?` (single char)
- **Algorithm**: Backtracking with star position tracking
- **Use Cases**: `news.*` matches `news.tech`, `news.sports`

## 📚 Documentation

- [PROJECT_COMPLETE.md](PROJECT_COMPLETE.md) - Detailed implementation guide
- [RESUME_SECTION.txt](RESUME_SECTION.txt) - Resume bullets and interview prep
- [PUBSUB_IMPLEMENTATION.md](PUBSUB_IMPLEMENTATION.md) - Pub/Sub deep dive

## 🏆 Key Achievements

- ✅ **RESP Protocol Compliant**: Wire-compatible with Redis
- ✅ **Production-Ready**: Memory limits, eviction, error handling
- ✅ **Clean Architecture**: 4 modular components
- ✅ **Comprehensive Testing**: 8 test suites, all passing
- ✅ **Thread-Safe**: No race conditions, proper synchronization
- ✅ **Well-Documented**: Code comments, README, guides

## 🤝 Contributing

This is a learning project demonstrating systems programming concepts. Feel free to fork and experiment!

## 📝 License

MIT License - see LICENSE file for details

## 👨‍💻 Author

**Rudra Patel**
- GitHub: [@rudra2311-patel](https://github.com/rudra2311-patel)
- Project: myownredis

---

**⭐ Star this repo if you find it helpful!**
