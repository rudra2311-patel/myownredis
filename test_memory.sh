#!/bin/bash

echo "=========================================="
echo "Redis Clone - Memory Management Test Suite"
echo "=========================================="
echo

PASSED=0
FAILED=0

# Test 1: MEMORY STATS command
echo "Test 1: MEMORY STATS command"
RESULT=$(echo -ne '*2\r\n$6\r\nMEMORY\r\n$5\r\nSTATS\r\n' | nc -q 1 localhost 6379 | grep -o "used_memory")
if [[ "$RESULT" == "used_memory" ]]; then
  echo "✓ PASS - MEMORY STATS returns statistics"
  ((PASSED++))
else
  echo "✗ FAIL - MEMORY STATS not working"
  ((FAILED++))
fi
echo

# Test 2: MEMORY USAGE for existing key
echo "Test 2: MEMORY USAGE command"
# Set a key first
echo -ne '*3\r\n$3\r\nSET\r\n$7\r\ntestkey\r\n$10\r\ntestvalue1\r\n' | nc -q 1 localhost 6379 > /dev/null
# Check memory usage
RESULT=$(echo -ne '*3\r\n$6\r\nMEMORY\r\n$5\r\nUSAGE\r\n$7\r\ntestkey\r\n' | nc -q 1 localhost 6379)
if [[ "$RESULT" == ":"* ]]; then
  echo "✓ PASS - MEMORY USAGE returns integer: $RESULT"
  ((PASSED++))
else
  echo "✗ FAIL - MEMORY USAGE not working: $RESULT"
  ((FAILED++))
fi
echo

# Test 3: CONFIG SET/GET maxmemory
echo "Test 3: CONFIG SET/GET maxmemory"
echo -ne '*4\r\n$6\r\nCONFIG\r\n$3\r\nSET\r\n$9\r\nmaxmemory\r\n$5\r\n50000\r\n' | nc -q 1 localhost 6379 > /dev/null
RESULT=$(echo -ne '*3\r\n$6\r\nCONFIG\r\n$3\r\nGET\r\n$9\r\nmaxmemory\r\n' | nc -q 1 localhost 6379)
if [[ "$RESULT" == *"50000"* ]]; then
  echo "✓ PASS - CONFIG SET/GET maxmemory works"
  ((PASSED++))
else
  echo "✗ FAIL - CONFIG maxmemory not working"
  ((FAILED++))
fi
echo

# Test 4: Memory tracking on SET
echo "Test 4: Memory tracking on SET operations"
echo -ne '*3\r\n$3\r\nSET\r\n$4\r\nkey1\r\n$20\r\n12345678901234567890\r\n' | nc -q 1 localhost 6379 > /dev/null
USAGE=$(echo -ne '*3\r\n$6\r\nMEMORY\r\n$5\r\nUSAGE\r\n$4\r\nkey1\r\n' | nc -q 1 localhost 6379)
if [[ "$USAGE" =~ ^:[0-9]+$ ]]; then
  echo "✓ PASS - Memory tracked for SET: $USAGE bytes"
  ((PASSED++))
else
  echo "✗ FAIL - Memory not tracked properly"
  ((FAILED++))
fi
echo

# Test 5: Hash memory tracking
echo "Test 5: Hash memory tracking"
echo -ne '*4\r\n$4\r\nHSET\r\n$5\r\nmyhash\r\n$6\r\nfield1\r\n$6\r\nvalue1\r\n' | nc -q 1 localhost 6379 > /dev/null
USAGE=$(echo -ne '*3\r\n$6\r\nMEMORY\r\n$5\r\nUSAGE\r\n$5\r\nmyhash\r\n' | nc -q 1 localhost 6379)
if [[ "$USAGE" =~ ^:[0-9]+$ ]]; then
  echo "✓ PASS - Hash memory tracked: $USAGE bytes"
  ((PASSED++))
else
  echo "✗ FAIL - Hash memory not tracked"
  ((FAILED++))
fi
echo

# Test 6: List memory tracking
echo "Test 6: List memory tracking"
echo -ne '*3\r\n$5\r\nLPUSH\r\n$6\r\nmylist\r\n$10\r\nelement123\r\n' | nc -q 1 localhost 6379 > /dev/null
USAGE=$(echo -ne '*3\r\n$6\r\nMEMORY\r\n$5\r\nUSAGE\r\n$6\r\nmylist\r\n' | nc -q 1 localhost 6379)
if [[ "$USAGE" =~ ^:[0-9]+$ ]]; then
  echo "✓ PASS - List memory tracked: $USAGE bytes"
  ((PASSED++))
else
  echo "✗ FAIL - List memory not tracked"
  ((FAILED++))
fi
echo

# Test 7: Set memory tracking
echo "Test 7: Set memory tracking"
echo -ne '*3\r\n$4\r\nSADD\r\n$5\r\nmyset\r\n$7\r\nmember1\r\n' | nc -q 1 localhost 6379 > /dev/null
USAGE=$(echo -ne '*3\r\n$6\r\nMEMORY\r\n$5\r\nUSAGE\r\n$5\r\nmyset\r\n' | nc -q 1 localhost 6379)
if [[ "$USAGE" =~ ^:[0-9]+$ ]]; then
  echo "✓ PASS - Set memory tracked: $USAGE bytes"
  ((PASSED++))
else
  echo "✗ FAIL - Set memory not tracked"
  ((FAILED++))
fi
echo

echo "=========================================="
echo "Results: $PASSED passed, $FAILED failed"
echo "=========================================="
echo

if [ $FAILED -eq 0 ]; then
  echo "✓ All memory management tests PASSED!"
  exit 0
else
  echo "✗ Some tests failed"
  exit 1
fi
