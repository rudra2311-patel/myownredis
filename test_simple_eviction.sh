#!/bin/bash

echo "==================================================" 
echo "Simple Eviction Test"
echo "=================================================="
echo

# Clear any existing data
echo "Resetting server..."
pkill myredis
sleep 1
cd /home/atel_rudra/myredis/build && ./myredis > /dev/null 2>&1 &
sleep 0.5

# Set small memory limit
echo "Setting maxmemory to 500 bytes..."
echo -ne '*4\r\n$6\r\nCONFIG\r\n$3\r\nSET\r\n$9\r\nmaxmemory\r\n$3\r\n500\r\n' | nc -q 1 localhost 6379
echo

# Set LRU policy
echo "Setting eviction policy to allkeys-lru..."
echo -ne '*4\r\n$6\r\nCONFIG\r\n$3\r\nSET\r\n$16\r\nmaxmemory-policy\r\n$12\r\nallkeys-lru\r\n' | nc -q 1 localhost 6379
echo

# Add first key
echo "Adding key1 (50 bytes)..."
echo -ne "*3\r\n\$3\r\nSET\r\n\$4\r\nkey1\r\n\$50\r\n$(printf '%0.s-' {1..50})\r\n" | nc -q 1 localhost 6379
echo

# Check memory
echo "Memory after key1:"
echo -ne '*2\r\n$6\r\nMEMORY\r\n$5\r\nSTATS\r\n' | nc -q 1 localhost 6379 | grep "used_memory\|evicted"
echo

# Add second key  
echo "Adding key2 (50 bytes)..."
echo -ne "*3\r\n\$3\r\nSET\r\n\$4\r\nkey2\r\n\$50\r\n$(printf '%0.s-' {1..50})\r\n" | nc -q 1 localhost 6379
echo

# Check memory
echo "Memory after key2:"
echo -ne '*2\r\n$6\r\nMEMORY\r\n$5\r\nSTATS\r\n' | nc -q 1 localhost 6379 | grep "used_memory\|evicted"
echo

# Add more keys to exceed limit
for i in {3..15}; do
  echo "Adding key$i (50 bytes)..."
  echo -ne "*3\r\n\$3\r\nSET\r\n\$4\r\nkey$i\r\n\$50\r\n$(printf '%0.s-' {1..50})\r\n" | nc -q 1 localhost 6379
done
echo

# Final memory stats
echo "Final memory stats:"
echo -ne '*2\r\n$6\r\nMEMORY\r\n$5\r\nSTATS\r\n' | nc -q 1 localhost 6379
echo

# Check which keys exist
echo "Keys that still exist:"
for i in {1..15}; do
  EXISTS=$(echo -ne "*2\r\n\$6\r\nEXISTS\r\n\$4\r\nkey$i\r\n" | nc -q 1 localhost 6379)
  if [[ "$EXISTS" == ":1" ]]; then
    echo "  key$i: EXISTS"
  fi
done
echo

echo "=================================================="
echo "Test complete!"
echo "=================================================="
