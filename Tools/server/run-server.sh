#!/bin/sh
# Starts the Xenia world headless. The Game build (launcher engine) runs as a listen server with no screen or sound;
# -XeniaServer makes the game code treat it as the always-on server (no local player, world save, ledgers, away raids).
# Swap to a true XeniaServer build later by pointing EXE at Binaries/Linux/XeniaServer.
#   XeniaControlDir: deploy.sh drops "restart-request" there (seconds of warning) for a save-and-restart
#   XeniaTicketKeyFile: the key shared with the accounts service, to check players' sign-in tickets (never logged)
#   t.MaxFPS 30: the world needs ~30 ticks a second, not 120 (keeps the shared box calm)
#   LogNet/LogLoad at Warning: their normal lines print the join URL, which carries the player's short-lived ticket
#   v0.7: the chatty startup/net categories are at Warning/Error too, so real errors and the Xenia* lines stand out
#   (the world drops to 10 ticks a second by itself while nobody is on: XeniaIdle lines)
cd "$(dirname "$0")"
PORT="${XENIA_PORT:-7777}"
exec ./Xenia.sh "/Game/XeniaSlice?listen" -XeniaServer -port="$PORT" \
  -XeniaControlDir=/opt/xenia/control -XeniaTicketKeyFile=/opt/xenia/secrets/ticket.key \
  -nullrhi -nosound -unattended -nosplash -log -stdout -NoVerifyGC "-ExecCmds=t.MaxFPS 30" "-LogCmds=LogNet Warning, LogLoad Warning, LogCharacterMovement Error, LogNetTraffic Error, LogNetPackageMap Error, LogNetSerialization Error, LogRep Error, LogNetPlayerMovement Error, LogCsvProfiler Error, LogPluginManager Warning, LogConfig Warning, LogDevObjectVersion Warning, LogNNERuntimeORT Error, LogStreaming Warning, LogChaosDD Warning"
