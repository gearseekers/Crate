#!/bin/sh
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
# build both versions and run every test
cd "$(dirname "$0")/.." || exit 1
make 2>&1 | grep -E 'warning: [^b]|error' | grep -v 'note.GNU'; make OUT=crate-faults DEFS=-DFAULTS >/dev/null 2>&1
exec timeout 1800 python3 tests/e2e.py "$@"
