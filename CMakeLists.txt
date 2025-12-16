cmake_minimum_required(VERSION 3.20)
project(myredis LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(myredis
  src/main.cpp
  # Core database operations (modular)
  src/core/db_core.cpp
  src/core/string_ops.cpp
  src/core/list_ops.cpp
  src/core/hash_ops.cpp
  src/core/set_ops.cpp
  src/core/stream_ops.cpp
  src/core/key_ops.cpp
  src/core/pubsub_ops.cpp
  src/core/memory_ops.cpp
  # Protocol and server
  src/protocol/resp.cpp
  src/server/handler.cpp
  # Memory management
  src/memory/manager.cpp
  src/memory/lazy_deletion.cpp
)

target_link_libraries(myredis pthread)
