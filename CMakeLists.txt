cmake_minimum_required(VERSION 3.20)
project(myredis LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(myredis
  src/main.cpp
  src/protocol/resp.cpp
  src/core/db.cpp
  src/server/handler.cpp
  src/memory/manager.cpp
  src/memory/lazy_deletion.cpp
)

target_link_libraries(myredis pthread)
