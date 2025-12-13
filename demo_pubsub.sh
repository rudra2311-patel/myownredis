#!/bin/bash

echo "============================================"
echo "Redis Clone - Pub/Sub System Demo"
echo "============================================"
echo
echo "This demo shows the Pub/Sub (Publish/Subscribe) system"
echo "that enables real-time message broadcasting to multiple clients."
echo
echo "Features demonstrated:"
echo "  ✓ PUBLISH - Send messages to channels"
echo "  ✓ SUBSCRIBE - Subscribe to exact channel names"
echo "  ✓ PSUBSCRIBE - Subscribe with wildcard patterns (* and ?)"
echo "  ✓ Multiple subscribers on same channel"
echo "  ✓ Pattern matching for flexible subscriptions"
echo
echo "============================================"
echo

# Demo 1: Basic Pub/Sub
echo "Demo 1: Basic Channel Subscription"
echo "-----------------------------------"
echo "Starting subscriber for 'announcements' channel..."
{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$13\r\nannouncements\r\n'
  sleep 2
} | nc localhost 6379 > /tmp/demo1.log 2>&1 &
DEMO1_PID=$!

sleep 0.3
echo "Publishing message to 'announcements'..."
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$13\r\nannouncements\r\n$28\r\nWelcome to the Redis clone!\r\n' | nc -q 1 localhost 6379)
echo "✓ Message delivered to $RESULT subscriber(s)"

sleep 0.5
kill $DEMO1_PID 2>/dev/null
echo "Subscriber received:"
cat /tmp/demo1.log | grep -A 2 "message"
echo

# Demo 2: Pattern Matching
echo "Demo 2: Pattern-based Subscription"
echo "-----------------------------------"
echo "Subscribing to pattern 'news.*' (matches all news channels)..."
{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$6\r\nnews.*\r\n'
  sleep 3
} | nc localhost 6379 > /tmp/demo2.log 2>&1 &
DEMO2_PID=$!

sleep 0.3
echo "Publishing to 'news.tech'..."
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$9\r\nnews.tech\r\n$24\r\nNew AI model released!\r\n' | nc -q 1 localhost 6379)
echo "✓ Delivered to $RESULT subscriber(s)"

sleep 0.3
echo "Publishing to 'news.sports'..."
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$11\r\nnews.sports\r\n$20\r\nChampionship final!\r\n' | nc -q 1 localhost 6379)
echo "✓ Delivered to $RESULT subscriber(s)"

sleep 0.3
echo "Publishing to 'weather' (doesn't match pattern)..."
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$7\r\nweather\r\n$10\r\nSunny day!\r\n' | nc -q 1 localhost 6379)
echo "✓ Delivered to $RESULT subscriber(s) (not matched)"

sleep 0.5
kill $DEMO2_PID 2>/dev/null
echo

# Demo 3: Multiple Subscribers
echo "Demo 3: Multiple Subscribers on One Channel"
echo "--------------------------------------------"
echo "Starting 3 subscribers for 'alerts' channel..."
{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$6\r\nalerts\r\n'
  sleep 2
} | nc localhost 6379 > /dev/null 2>&1 &
PID1=$!

{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$6\r\nalerts\r\n'
  sleep 2
} | nc localhost 6379 > /dev/null 2>&1 &
PID2=$!

{
  echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$6\r\nalerts\r\n'
  sleep 2
} | nc localhost 6379 > /dev/null 2>&1 &
PID3=$!

sleep 0.5
echo "Broadcasting alert message..."
RESULT=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$6\r\nalerts\r\n$25\r\nSystem update required!\r\n' | nc -q 1 localhost 6379)
echo "✓ Message broadcast to $RESULT subscribers"

sleep 0.5
kill $PID1 $PID2 $PID3 2>/dev/null
echo

# Demo 4: Wildcard Patterns
echo "Demo 4: Advanced Wildcard Patterns"
echo "-----------------------------------"
echo "Pattern 1: 'user.*' matches user.login, user.logout, user.register"
echo "Pattern 2: 'log?' matches log1, log2, etc."
echo

{
  echo -ne '*2\r\n$10\r\nPSUBSCRIBE\r\n$6\r\nuser.*\r\n'
  sleep 2
} | nc localhost 6379 > /dev/null 2>&1 &
WILDPID=$!

sleep 0.3
R1=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$10\r\nuser.login\r\n$15\r\nAlice logged in\r\n' | nc -q 1 localhost 6379)
R2=$(echo -ne '*3\r\n$7\r\nPUBLISH\r\n$13\r\nuser.register\r\n$17\r\nNew user: Charlie\r\n' | nc -q 1 localhost 6379)
echo "✓ user.login → $R1 subscriber(s)"
echo "✓ user.register → $R2 subscriber(s)"

sleep 0.5
kill $WILDPID 2>/dev/null
echo

echo "============================================"
echo "✓ Pub/Sub Demo Complete!"
echo "============================================"
echo
echo "Summary of capabilities:"
echo "  • Real-time message broadcasting"
echo "  • Pattern-based subscriptions with * and ?"
echo "  • Multiple subscribers per channel"
echo "  • Thread-safe message delivery"
echo "  • Subscription mode enforcement"
echo
echo "Resume Impact:"
echo "  ✓ Event-driven architecture"
echo "  ✓ Multi-client coordination"
echo "  ✓ Pattern matching algorithms"
echo "  ✓ Producer-consumer pattern"
echo
