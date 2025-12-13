#!/bin/bash

echo "================================================"
echo "Final Validation: Pub/Sub System"
echo "================================================"
echo

PASSED=0
FAILED=0

# Test 1: PUBLISH to empty channel
echo -n "Test 1: PUBLISH to empty channel... "
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$4\r\ntest\r\n$3\r\nmsg\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
if [[ "$RESULT" == ":0" ]]; then
  echo "✓ PASS"
  ((PASSED++))
else
  echo "✗ FAIL (got: $RESULT, expected: :0)"
  ((FAILED++))
fi

# Test 2: PUBLISH to channel with 1 subscriber
echo -n "Test 2: PUBLISH with 1 subscriber... "
{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$5\r\ntest2\r\n'
  sleep 1
} | nc localhost 6379 > /dev/null 2>&1 &
PID=$!
sleep 0.3
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$5\r\ntest2\r\n$3\r\nmsg\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
kill $PID 2>/dev/null
if [[ "$RESULT" == ":1" ]]; then
  echo "✓ PASS"
  ((PASSED++))
else
  echo "✗ FAIL (got: $RESULT, expected: :1)"
  ((FAILED++))
fi

# Test 3: Pattern matching news.*
echo -n "Test 3: Pattern matching (news.*)... "
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$6\r\nnews.*\r\n'
  sleep 1
} | nc localhost 6379 > /dev/null 2>&1 &
PID=$!
sleep 0.3
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$11\r\nnews.sports\r\n$4\r\ntest\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
kill $PID 2>/dev/null
if [[ "$RESULT" == ":1" ]]; then
  echo "✓ PASS"
  ((PASSED++))
else
  echo "✗ FAIL (got: $RESULT, expected: :1)"
  ((FAILED++))
fi

# Test 4: Wildcard ch*
echo -n "Test 4: Wildcard pattern (ch*)... "
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$3\r\nch*\r\n'
  sleep 1
} | nc localhost 6379 > /dev/null 2>&1 &
PID=$!
sleep 0.3
R1=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$4\r\nchat\r\n$1\r\na\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
R2=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$7\r\nchannel\r\n$1\r\nb\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
kill $PID 2>/dev/null
if [[ "$R1" == ":1" ]] && [[ "$R2" == ":1" ]]; then
  echo "✓ PASS"
  ((PASSED++))
else
  echo "✗ FAIL (got: $R1, $R2, expected: :1, :1)"
  ((FAILED++))
fi

# Test 5: Non-matching pattern
echo -n "Test 5: Non-matching pattern... "
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$3\r\nfoo\r\n'
  sleep 1
} | nc localhost 6379 > /dev/null 2>&1 &
PID=$!
sleep 0.3
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$3\r\nbar\r\n$1\r\nx\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
kill $PID 2>/dev/null
if [[ "$RESULT" == ":0" ]]; then
  echo "✓ PASS"
  ((PASSED++))
else
  echo "✗ FAIL (got: $RESULT, expected: :0)"
  ((FAILED++))
fi

# Test 6: Multiple subscribers
echo -n "Test 6: Multiple subscribers... "
{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$6\r\nmulti1\r\n'
  sleep 1
} | nc localhost 6379 > /dev/null 2>&1 &
P1=$!
{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$6\r\nmulti1\r\n'
  sleep 1
} | nc localhost 6379 > /dev/null 2>&1 &
P2=$!
{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$6\r\nmulti1\r\n'
  sleep 1
} | nc localhost 6379 > /dev/null 2>&1 &
P3=$!
sleep 0.4
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$6\r\nmulti1\r\n$1\r\nm\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
kill $P1 $P2 $P3 2>/dev/null
if [[ "$RESULT" == ":3" ]]; then
  echo "✓ PASS"
  ((PASSED++))
else
  echo "✗ FAIL (got: $RESULT, expected: :3)"
  ((FAILED++))
fi

# Test 7: Question mark wildcard
echo -n "Test 7: Question mark wildcard (h?llo)... "
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$5\r\nh?llo\r\n'
  sleep 1
} | nc localhost 6379 > /dev/null 2>&1 &
PID=$!
sleep 0.3
R1=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$5\r\nhello\r\n$1\r\na\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
R2=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$5\r\nhallo\r\n$1\r\nb\r\n' | nc -q 1 localhost 6379 | tr -d '\r\n ')
kill $PID 2>/dev/null
if [[ "$R1" == ":1" ]] && [[ "$R2" == ":1" ]]; then
  echo "✓ PASS"
  ((PASSED++))
else
  echo "✗ FAIL (got: $R1, $R2)"
  ((FAILED++))
fi

echo
echo "================================================"
echo "Results: $PASSED passed, $FAILED failed"
echo "================================================"
echo

if [ $FAILED -eq 0 ]; then
  echo "✓ All Pub/Sub tests PASSED!"
  exit 0
else
  echo "✗ Some tests failed"
  exit 1
fi
