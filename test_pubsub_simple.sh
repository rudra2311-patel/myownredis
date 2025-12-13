#!/bin/bash

echo "=== Simple Pub/Sub Test ==="
echo

echo "Test 1: PUBLISH to channel with no subscribers (expect 0)"
echo -ne '*3\r\n$7\r\nPUBLISH\r\n$7\r\nchannel\r\n$5\r\nhello\r\n' | nc -q 1 localhost 6379
echo

echo "Test 2: PUBLISH to another empty channel (expect 0)"
echo -ne '*3\r\n$7\r\nPUBLISH\r\n$5\r\nnews1\r\n$11\r\nhello world\r\n' | nc -q 1 localhost 6379
echo

echo "Test 3: Test pattern matching directly"
echo "Creating subscriber for pattern 'news.*' in background..."
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$6\r\nnews.*\r\n'
  sleep 3
} | nc localhost 6379 > /tmp/subscriber1.log 2>&1 &
SUB_PID=$!

sleep 1

echo "Publishing to 'news.sports' (should reach 1 subscriber)..."
echo -ne '*3\r\n$7\r\nPUBLISH\r\n$11\r\nnews.sports\r\n$4\r\ngoal\r\n' | nc -q 1 localhost 6379
echo

sleep 1
kill $SUB_PID 2>/dev/null

echo "Subscriber output:"
cat /tmp/subscriber1.log
echo

echo "=== Tests Complete ==="
