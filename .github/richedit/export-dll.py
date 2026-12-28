#!/usr/bin/env python3
"""Copy a built riched20.dll with Wine's builtin marker cleared, so that Wine loads it as a native DLL."""
import sys

src, dst = sys.argv[1:3]
data = open(src, "rb").read()
if data[0x40:0x50] != b"Wine builtin DLL":
    sys.exit(f"{src}: no builtin marker found")
open(dst, "wb").write(data[:0x40] + b"\0" * 32 + data[0x60:])
