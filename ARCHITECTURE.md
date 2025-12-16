# Code Organization - Modular Structure

## Overview
The codebase has been refactored into a clean modular architecture where each file handles a specific category of operations.

## Structure

```
src/core/
├── db.h                 # Header with all declarations
├── db_core.cpp         # Core: Constructor, Destructor, Helper functions (20 LOC)
├── string_ops.cpp      # String operations: SET, GET, TYPE (80 LOC)
├── list_ops.cpp        # List operations: LPUSH, RPUSH, LPOP, LRANGE, LLEN, BLPOP (230 LOC)
├── hash_ops.cpp        # Hash operations: HSET, HGET, HGETALL, HDEL, HEXISTS, HLEN (140 LOC)
├── set_ops.cpp         # Set operations: SADD, SMEMBERS, SISMEMBER, SREM, SCARD, SINTER (170 LOC)
├── stream_ops.cpp      # Stream operations: XADD (50 LOC)
├── key_ops.cpp         # Key operations: DEL, EXISTS (30 LOC)
├── pubsub_ops.cpp      # Pub/Sub: PUBLISH, SUBSCRIBE, PSUBSCRIBE, pattern matching (160 LOC)
└── memory_ops.cpp      # Memory management: eviction, tracking, statistics (120 LOC)
```

## Benefits

### 1. **Maintainability**
- Each file focuses on one data type or feature
- Easy to locate and modify specific operations
- Reduced cognitive load when working on a feature

### 2. **Readability**
- Clear separation of concerns
- File names indicate exactly what they contain
- Smaller files are easier to understand

### 3. **Parallel Development**
- Multiple developers can work on different data types simultaneously
- Minimal merge conflicts

### 4. **Testing**
- Can compile and test individual modules
- Easier to isolate bugs to specific operations

### 5. **Build Performance**
- Parallel compilation of multiple small files
- Only recompile changed modules

## File Breakdown

### db_core.cpp (20 lines)
- `DB()` - Constructor
- `~DB()` - Destructor  
- `expired_unlocked()` - Helper for TTL checking

### string_ops.cpp (80 lines)
- `set()` - Store string value with optional expiry
- `get()` - Retrieve string value
- `type()` - Get type of key

### list_ops.cpp (230 lines)
- `lpush()` - Push to list head
- `rpush()` - Push to list tail
- `lpop()` - Pop from list head
- `lrange()` - Get range of elements
- `llen()` - Get list length
- `blpop()` - Blocking pop with timeout
- `notify_blocked_clients()` - Wake up blocked clients

### hash_ops.cpp (140 lines)
- `hset()` - Set hash field
- `hget()` - Get hash field
- `hgetall()` - Get all fields
- `hdel()` - Delete fields
- `hexists()` - Check field existence
- `hlen()` - Get hash size

### set_ops.cpp (170 lines)
- `sadd()` - Add members to set
- `smembers()` - Get all members
- `sismember()` - Check membership
- `srem()` - Remove members
- `scard()` - Get set size
- `sinter()` - Set intersection

### stream_ops.cpp (50 lines)
- `xadd()` - Add entry to stream

### key_ops.cpp (30 lines)
- `del()` - Delete keys
- `exists()` - Check key existence

### pubsub_ops.cpp (160 lines)
- `publish()` - Publish message to channel
- `subscribe()` - Subscribe to channel
- `unsubscribe()` - Unsubscribe from channel
- `psubscribe()` - Pattern subscribe
- `punsubscribe()` - Pattern unsubscribe
- `get_subscriptions()` - Get client subscriptions
- `get_pattern_subscriptions()` - Get pattern subscriptions
- `cleanup_client_subscriptions()` - Clean up on disconnect
- `pattern_match()` - Wildcard matching algorithm

### memory_ops.cpp (120 lines)
- `set_max_memory()` - Configure memory limit
- `set_eviction_policy()` - Configure eviction policy
- `get_memory_stats()` - Retrieve memory statistics
- `get_memory_usage()` - Get key memory usage
- `track_key_memory()` - Track memory for key
- `try_evict_if_needed()` - Evict keys when memory full
- `calculate_value_size()` - Estimate value size

## Total: 1000 LOC split across 9 focused files
**Before:** 1 file × 1150 lines = hard to navigate  
**After:** 9 files × ~125 lines avg = easy to understand

## Compile-time Benefits
- Parallel compilation: 9 files compile simultaneously
- Incremental builds: Only changed files recompile
- Better error isolation: Compiler errors point to specific modules
