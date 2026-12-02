#!/bin/sh
# Starts the Xenia world headless. The Game build (launcher engine) runs as a listen server with no screen or sound;
# -XeniaServer makes the game code treat it as the always-on server (no local player, world save, ledgers, away raids).
# Swap to a true XeniaServer build later by pointing EXE at Binaries/Linux/XeniaServer.
#   XeniaControlDir: deploy.sh drops "restart-request" there (seconds of warning) for a save-and-restart
#   XeniaTicketKeyFile: the key shared with the accounts service, to check players' sign-in tickets (never logged)
#   LogNet/LogLoad at Warning: their normal lines print the join URL, which carries the player's short-lived ticket
cd "$(dirname "$0")"
PORT="${XENIA_PORT:-7777}"
exec ./Xenia.sh "/Game/XeniaSlice?listen" -XeniaServer -port="$PORT" \
  -XeniaControlDir=/opt/xenia/control -XeniaTicketKeyFile=/opt/xenia/secrets/ticket.key \
  -nullrhi -nosound -unattended -nosplash -log -stdout -NoVerifyGC "-LogCmds=LogNet Warning, LogLoad Warning, LogCharacterMovement Error"
