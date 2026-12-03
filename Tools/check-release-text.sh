#!/bin/bash
# Pre-pack check (v0.13): every player-facing text that names "the current version" must match Xenia::Version.
# Run from the repo root before packing the source for the laptop:  bash Tools/check-release-text.sh
set -e
V=$(grep -oP 'Version = TEXT\("\K[0-9.]+' Source/Xenia/XeniaTypes.h)
fail=0
chk() { if ! grep -q "$2" "$1"; then echo "STALE: $1 (want: $2)"; fail=1; fi; }
chk Config/DefaultGame.ini "ProjectVersion=$V"
chk Tools/laptop-scripts/README-ship.txt "^XENIA v$V "
chk Tools/laptop-scripts/README-ship.txt "NEW IN v$V"
chk Tools/handoff/HOW-TO-PLAY.txt "(version $V)"
chk README.md "playable build is \*\*v$V"
[ $fail = 0 ] && echo "release text OK for v$V" || { echo "fix the text above before packing"; exit 1; }
