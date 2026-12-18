import os
import sys
import time

scenario = sys.argv[1]
os.read(0, 1024)
if scenario == "fragment":
    data = b"\x93\x02\xa4ping\x90\x94\x01\x01\xc0\xa2ok"
    for byte in data:
        os.write(1, bytes([byte]))
elif scenario == "error":
    os.write(1, b"\x94\x01\x01\x92\x00\xa4oops\xc0")
elif scenario == "malformed":
    os.write(1, b"\xc1")
elif scenario == "stderr":
    os.write(2, b"x" * 100000)
elif scenario == "hang":
    time.sleep(10)
