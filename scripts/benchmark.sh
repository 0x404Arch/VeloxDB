#!/bin/bash

echo "=== Benchmarking VeloxDB (pipelined) ==="
redis-benchmark -p 6379 -n 100000 -c 50 -q -t set,get -P 16

echo ""

echo "=== Benchmarking Real Redis (pipelined) ==="
redis-benchmark -p 6380 -n 100000 -c 50 -q -t set,get -P 16
