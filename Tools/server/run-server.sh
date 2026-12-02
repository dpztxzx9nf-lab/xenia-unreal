#!/bin/sh
# Starts the Xenia world headless. The Game build (launcher engine) runs as a listen server with no screen or sound;
# -XeniaServer makes the game code treat it as the always-on server (no local player, world save, ledgers, away raids).
# Swap to a true XeniaServer build later by pointing EXE at Binaries/Linux/XeniaServer.
cd "$(dirname "$0")"
PORT="${XENIA_PORT:-7777}"
exec ./Xenia.sh "/Game/XeniaSlice?listen" -XeniaServer -port="$PORT" -nullrhi -nosound -unattended -nosplash -log -NoVerifyGC
