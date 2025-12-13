#!/bin/bash

echo "=== Comprehensive Pub/Sub Tests ==="
echo

# Test 1: Basic PUBLISH (no subscribers)
echo "Test 1: PUBLISH with no subscribers"
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$7\r\nchannel\r\n$5\r\nhello\r\n' | nc -q 1 localhost 6379)
echo "Result: $RESULT (expected :0)"
echo

# Test 2: Pattern matching test
echo "Test 2: Pattern matching (news.* should match news.sports)"
# Start pattern subscriber
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$6\r\nnews.*\r\n'
  sleep 2
} | nc localhost 6379 > /tmp/pattern_sub.log 2>&1 &
PID1=$!

sleep 0.5

# Publish to matching channel
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$11\r\nnews.sports\r\n$4\r\ngoal\r\n' | nc -q 1 localhost 6379)
echo "PUBLISH to news.sports: $RESULT (expected :1)"

sleep 0.5
kill $PID1 2>/dev/null
echo "Pattern subscriber output:"
cat /tmp/pattern_sub.log
echo

# Test 3: Wildcard * pattern
echo "Test 3: Wildcard pattern (ch* should match chat and channel)"
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$3\r\nch*\r\n'
  sleep 2
} | nc localhost 6379 > /tmp/wildcard_sub.log 2>&1 &
PID2=$!

sleep 0.5

RESULT1=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$4\r\nchat\r\n$7\r\nmessage\r\n' | nc -q 1 localhost 6379)
echo "PUBLISH to chat: $RESULT1 (expected :1)"

RESULT2=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$7\r\nchannel\r\n$4\r\ntest\r\n' | nc -q 1 localhost 6379)
echo "PUBLISH to channel: $RESULT2 (expected :1)"

RESULT3=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$5\r\nother\r\n$2\r\nno\r\n' | nc -q 1 localhost 6379)
echo "PUBLISH to other: $RESULT3 (expected :0 - doesn't match ch*)"

sleep 0.5
kill $PID2 2>/dev/null
echo "Wildcard subscriber output:"
cat /tmp/wildcard_sub.log
echo

# Test 4: Multiple subscribers on same channel
echo "Test 4: Multiple subscribers on same channel"
{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$5\r\nalert\r\n'
  sleep 2
} | nc localhost 6379 > /tmp/sub1.log 2>&1 &
PID3=$!

{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$5\r\nalert\r\n'
  sleep 2
} | nc localhost 6379 > /tmp/sub2.log 2>&1 &
PID4=$!

sleep 0.5

RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$5\r\nalert\r\n$9\r\nimportant\r\n' | nc -q 1 localhost 6379)
echo "PUBLISH to alert with 2 subscribers: $RESULT (expected :2)"

sleep 0.5
kill $PID3 $PID4 2>/dev/null
echo

# Test 5: Question mark wildcard
echo "Test 5: Question mark wildcard (h?llo should match hello and hallo)"
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$5\r\nh?llo\r\n'
  sleep 2
} | nc localhost 6379 > /tmp/question_sub.log 2>&1 &
PID5=$!

sleep 0.5

RESULT1=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$5\r\nhello\r\n$5\r\nworld\r\n' | nc -q 1 localhost 6379)
echo "PUBLISH to hello: $RESULT1 (expected :1)"

RESULT2=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$5\r\nhallo\r\n$4\r\nwelt\r\n' | nc -q 1 localhost 6379)
echo "PUBLISH to hallo: $RESULT2 (expected :1)"

RESULT3=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$6\r\nhelllo\r\n$2\r\nno\r\n' | nc -q 1 localhost 6379)
echo "PUBLISH to helllo: $RESULT3 (expected :0 - doesn't match h?llo)"

sleep 0.5
kill $PID5 2>/dev/null
echo

echo "=== All Tests Complete ==="
