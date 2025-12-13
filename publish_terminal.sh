#!/bin/bash

# Terminal 2: Publish messages to the channel
echo "Publishing message 1 to 'news'..."
echo -ne '*3\r\n$7\r\nPUBLISH\r\n$4\r\nnews\r\n$13\r\nFirst message\r\n' | nc -q 1 localhost 6379

echo ""
echo "Publishing message 2 to 'news'..."
echo -ne '*3\r\n$7\r\nPUBLISH\r\n$4\r\nnews\r\n$14\r\nSecond message\r\n' | nc -q 1 localhost 6379

echo ""
echo "Publishing message 3 to 'news'..."
echo -ne '*3\r\n$7\r\nPUBLISH\r\n$4\r\nnews\r\n$13\r\nThird message\r\n' | nc -q 1 localhost 6379

echo ""
echo "All messages published!"
