#!/usr/bin/env python3
# WP7: the transition scenario of tests/test_ioq.c at 128 and at 64 frames: largest difference of the 24-bit output words (full scale 8388607)
import sys, struct
a = open(sys.argv[1], "rb").read(); b = open(sys.argv[2], "rb").read()
n = len(a) // 4
if len(a) != len(b): print("FAIL different lengths"); sys.exit(1)
A = struct.unpack("<%di" % n, a); B = struct.unpack("<%di" % n, b)
d = max(abs(x - y) for x, y in zip(A, B)); k = sum(1 for x, y in zip(A, B) if x != y)
lim = 0.003 * 8388607
print("transitions: %d of %d words differ, largest %.6f of full scale (limit %.3f)" % (k, n, d / 8388607.0, lim / 8388607.0))
sys.exit(0 if d <= lim else 1)
