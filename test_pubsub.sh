#!/bin/bash

echo "=== Testing Pub/Sub System ==="
echo

# Test 1: Basic SUBSCRIBE and PUBLISH
echo "Test 1: Basic SUBSCRIBE and PUBLISH"
echo "Starting subscriber in background..."
(
  sleep 0.5
  echo -e '*2\r\n$9\r\nSUBSCRIBE\r\n$7\r\nchannel\r\n' | nc localhost 6379 &
  SUBSCRIBER_PID=$!
  sleep 1.5
  kill $SUBSCRIBER_PID 2>/dev/null
) &

sleep 0.7
echo "Publishing message to 'channel'..."
RESULT=$(echo -e '*3\r\n$7\r\nPUBLISH\r\n$7\r\nchannel\r\n$5\r\nhello\r\n' | nc localhost 6379)
echo "PUBLISH result: $RESULT"
sleep 1
echo

# Test 2: Multiple subscribers
echo "Test 2: Multiple subscribers on same channel"
(
  echo -e '*2\r\n$9\r\nSUBSCRIBE\r\n$5\r\nnews1\r\n' | nc localhost 6379 &
  sleep 3
) &
(
  echo -e '*2\r\n$9\r\nSUBSCRIBE\r\n$5\r\nnews1\r\n' | nc localhost 6379 &
  sleep 3
) &

sleep 0.5
echo "Publishing to 'news1' with 2 subscribers..."
RESULT=$(echo -e '*3\r\n$7\r\nPUBLISH\r\n$5\r\nnews1\r\n$9\r\nbreaking!\r\n' | nc localhost 6379)
echo "PUBLISH result (should be 2): $RESULT"
sleep 1
echo

# Test 3: Pattern subscription
echo "Test 3: Pattern subscription (PSUBSCRIBE)"
(
  echo -e '*2\r\n$10\r\nPSUBSCRIBE\r\n$6\r\nnews.*\r\n' | nc localhost 6379 &
  sleep 3
) &

sleep 0.5
echo "Publishing to 'news.sports'..."
RESULT=$(echo -e '*3\r\n$7\r\nPUBLISH\r\n$11\r\nnews.sports\r\n$15\r\ngoal scored!!!\r\n' | nc localhost 6379)
echo "PUBLISH result (should be 1): $RESULT"
echo

echo "Publishing to 'news.weather'..."
RESULT=$(echo -e '*3\r\n$7\r\nPUBLISH\r\n$12\r\nnews.weather\r\n$10\r\nsunny day!\r\n' | nc localhost 6379)
echo "PUBLISH result (should be 1): $RESULT"
sleep 1
echo

# Test 4: Wildcard patterns
echo "Test 4: Wildcard patterns with *"
(
  echo -e '*2\r\n$10\r\nPSUBSCRIBE\r\n$3\r\nch*\r\n' | nc localhost 6379 &
  sleep 3
) &

sleep 0.5
echo "Publishing to 'chat'..."
RESULT=$(echo -e '*3\r\n$7\r\nPUBLISH\r\n$4\r\nchat\r\n$7\r\nmessage\r\n' | nc localhost 6379)
echo "PUBLISH result (should be 1): $RESULT"
echo

echo "Publishing to 'channel99'..."
RESULT=$(echo -e '*3\r\n$7\r\nPUBLISH\r\n$9\r\nchannel99\r\n$4\r\ntest\r\n' | nc localhost 6379)
echo "PUBLISH result (should be 1): $RESULT"
sleep 1
echo

# Test 5: Publish to channel with no subscribers
echo "Test 5: PUBLISH to channel with no subscribers"
RESULT=$(echo -e '*3\r\n$7\r\nPUBLISH\r\n$11\r\nempty_topic\r\n$6\r\nsilent\r\n' | nc localhost 6379)
echo "PUBLISH result (should be 0): $RESULT"
echo

# Test 6: UNSUBSCRIBE
echo "Test 6: UNSUBSCRIBE"
(
  {
    echo -e '*2\r\n$9\r\nSUBSCRIBE\r\n$5\r\ntest1\r\n'
    sleep 0.5
    echo -e '*2\r\n$11\r\nUNSUBSCRIBE\r\n$5\r\ntest1\r\n'
    sleep 0.5
  } | nc localhost 6379
) &
sleep 2
echo

echo "=== All Pub/Sub tests completed! ==="
echo
echo "Check server logs and subscriber outputs above."
echo "Expected behavior:"
echo "- PUBLISH returns number of recipients"
echo "- Subscribers receive messages in RESP format"
echo "- Pattern matching works with * wildcard"
echo "- UNSUBSCRIBE removes subscriptions"
