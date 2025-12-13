#!/bin/bash

echo "Test: PUBLISH to empty channel (should return :0)"
echo -ne '*3\r\n$7\r\nPUBLISH\r\n$7\r\nchannel\r\n$5\r\nhello\r\n' | nc -q 1 localhost 6379

echo ""
echo "Test: PUBLISH to another empty channel (should return :0)"
echo -ne '*3\r\n$7\r\nPUBLISH\r\n$4\r\ntest\r\n$11\r\nhello world\r\n' | nc -q 1 localhost 6379

echo ""
echo "Done!"
