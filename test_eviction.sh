#!/bin/bash

echo "================================================"
echo "Memory Eviction Test - LRU Policy"
echo "================================================"
echo

# Set a small memory limit
echo "Step 1: Set maxmemory to 10KB (10240 bytes)"
echo -ne '*4\r\n$6\r\nCONFIG\r\n$3\r\nSET\r\n$9\r\nmaxmemory\r\n$5\r\n10240\r\n' | nc -q 1 localhost 6379
echo
echo

# Set LRU eviction policy
echo "Step 2: Set eviction policy to allkeys-lru"
echo -ne '*4\r\n$6\r\nCONFIG\r\n$3\r\nSET\r\n$16\r\nmaxmemory-policy\r\n$12\r\nallkeys-lru\r\n' | nc -q 1 localhost 6379
echo
echo

# Create keys
echo "Step 3: Creating 20 keys with 1KB values each..."
for i in {1..20}; do
  # Create 1KB value
  VALUE=$(printf '%0.s-' {1..1024})
  echo "  Creating evict_test_$i..."
  echo -ne "*3\r\n\$3\r\nSET\r\n\$14\r\nevict_test_$i\r\n\$1024\r\n$VALUE\r\n" | nc -q 1 localhost 6379 > /dev/null
done
echo "Done!"
echo

# Check memory stats
echo "Step 4: Check memory stats after insertions"
STATS=$(echo -ne '*2\r\n$6\r\nMEMORY\r\n$5\r\nSTATS\r\n' | nc -q 1 localhost 6379)
echo "$STATS"
echo

# Check which keys still exist
echo "Step 5: Check which keys still exist (some should be evicted)"
echo "------------------------------------------------------------"
EXISTING=0
EVICTED=0
for i in {1..20}; do
  EXISTS_RESULT=$(echo -ne "*2\r\n\$6\r\nEXISTS\r\n\$14\r\nevict_test_$i\r\n" | nc -q 1 localhost 6379)
  if [[ "$EXISTS_RESULT" == ":1" ]]; then
    echo "  evict_test_$i: EXISTS"
    ((EXISTING++))
  else
    echo "  evict_test_$i: EVICTED"
    ((EVICTED++))
  fi
done
echo
echo "Summary: $EXISTING keys exist, $EVICTED keys were evicted"
echo

# Access some old keys to make them recently used
echo "Step 6: Access keys 11-15 to update LRU"
for i in {11..15}; do
  echo -ne "*2\r\n\$6\r\nEXISTS\r\n\$14\r\nevict_test_$i\r\n" | nc -q 1 localhost 6379 > /dev/null
done
echo "Accessed keys 11-15"
echo

# Add more keys to trigger eviction
echo "Step 7: Add 5 more keys to trigger more eviction"
for i in {21..25}; do
  VALUE=$(printf '%0.s-' {1..1024})
  echo "  Creating evict_test_$i..."
  echo -ne "*3\r\n\$3\r\nSET\r\n\$14\r\nevict_test_$i\r\n\$1024\r\n$VALUE\r\n" | nc -q 1 localhost 6379 > /dev/null
done
echo

# Check final state
echo "Step 8: Final state - Which keys survived?"
echo "-------------------------------------------"
for i in {1..25}; do
  EXISTS_RESULT=$(echo -ne "*2\r\n\$6\r\nEXISTS\r\n\$14\r\nevict_test_$i\r\n" | nc -q 1 localhost 6379)
  if [[ "$EXISTS_RESULT" == ":1" ]]; then
    echo "  evict_test_$i: ✓ EXISTS"
  fi
done
echo

# Final memory stats
echo "Step 9: Final memory statistics"
echo "--------------------------------"
echo -ne '*2\r\n$6\r\nMEMORY\r\n$5\r\nSTATS\r\n' | nc -q 1 localhost 6379
echo

echo "================================================"
echo "✓ LRU Eviction Test Complete!"
echo "================================================"
echo
echo "Expected behavior:"
echo "  - Memory limit set to 10KB"
echo "  - Tried to insert 25 keys of 1KB each"
echo "  - Only ~9-10 keys should fit"
echo "  - Least recently used keys were evicted"
echo "  - Recently accessed keys (11-15) should survive longer"
echo
