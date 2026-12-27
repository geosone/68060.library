#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-only
# Copyright (C) 2026 SpeedUP PPC 1200 project
"""Turn a hex image of Motorola's M68060 Software Package (*.sa: lines of "dc.l $xxxxxxxx,...") into the binary
it stands for, so that the assembler can take it in with .incbin. Nothing is changed or left out.

usage: sa2bin.py <file.sa> <file.bin>
"""
import re
import sys


def convert(text):
    out = bytearray()
    for number, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        m = re.fullmatch(r'dc\.l\s+(\$[0-9a-fA-F]{8}(?:\s*,\s*\$[0-9a-fA-F]{8})*)', line)
        if not m:
            raise SystemExit('line %d: not a "dc.l" line: %r' % (number, line))
        for value in m.group(1).split(','):
            out += int(value.strip()[1:], 16).to_bytes(4, 'big')
    return bytes(out)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    with open(sys.argv[1], encoding='latin-1') as f:
        data = convert(f.read())
    if len(data) < 1024:
        raise SystemExit('%s: only %d bytes - not a package image' % (sys.argv[1], len(data)))
    with open(sys.argv[2], 'wb') as f:
        f.write(data)
