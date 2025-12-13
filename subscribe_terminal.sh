#!/bin/bash

# Terminal 1: Subscribe to a channel
echo "Subscribing to channel 'news'..."
echo "You should see subscription confirmation, then messages published to 'news'"
echo "Press Ctrl+C to exit"
echo ""

echo -ne '*2\r\n$9\r\nSUBSCRIBE\r\n$4\r\nnews\r\n' | nc localhost 6379
