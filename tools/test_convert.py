#!/usr/bin/env python3
"""Build tools/test_convert.cpp with the host compiler and run it against the mapping.

Usage: test_convert.py [map.json]   (default: tools/vgdd1_hangul_map.json)
"""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    map_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'vgdd1_hangul_map.json')
    mapping = json.load(open(map_path, encoding='utf-8'))
    feed = ''.join('%x %x\n' % (ord(h), c) for h, c in mapping.items())
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, 'test_convert')
        subprocess.check_call([os.environ.get('CXX', 'g++'), '-std=c++20', '-O1', '-Wall', '-Wextra', '-Werror',
                               '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                               os.path.join(HERE, 'test_convert.cpp'), '-o', exe])
        result = subprocess.run([exe], input=feed.encode())
    sys.exit(result.returncode)


if __name__ == '__main__':
    main()
