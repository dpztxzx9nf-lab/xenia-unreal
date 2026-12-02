#!/bin/bash
# Roll a new Xenia server build onto the box with a short in-game warning, then save and restart.
#   sudo ./deploy.sh xenia-server-linux-0.5.0.tgz
# Players get a 60 s countdown (warnings at 60, 30 and 10 s). Change it with XENIA_RESTART_WARN (5-600 seconds):
#   sudo XENIA_RESTART_WARN=30 ./deploy.sh build.tgz
set -euo pipefail
TGZ="${1:?usage: deploy.sh <xenia-server-linux.tgz>}"
WARN="${XENIA_RESTART_WARN:-60}"
ROOT=/opt/xenia
VER="$(date +%Y%m%d-%H%M%S)"
NEW="$ROOT/releases/$VER"

mkdir -p "$NEW" "$ROOT/control" "$ROOT/secrets"
tar -xzf "$TGZ" -C "$NEW"
cp "$(dirname "$0")/run-server.sh" "$NEW/run-server.sh"
chmod +x "$NEW/run-server.sh" "$NEW/Xenia.sh" 2>/dev/null || true
# the world, player records and logs live OUTSIDE the release folder so updates never touch them
mkdir -p "$ROOT/saved"
if [ -z "$(ls -A "$ROOT/saved" 2>/dev/null)" ] && [ -d "$ROOT/server/Xenia/Saved" ] && [ ! -L "$ROOT/server/Xenia/Saved" ]; then cp -a "$ROOT/server/Xenia/Saved/." "$ROOT/saved/"; fi
rm -rf "$NEW/Xenia/Saved"; ln -s "$ROOT/saved" "$NEW/Xenia/Saved"
chown -R xenia:xenia "$NEW" "$ROOT/control" "$ROOT/saved"
chmod 700 "$ROOT/secrets"

# point "server" at the new build (the running process keeps its old files until it restarts)
ln -sfn "$NEW" "$ROOT/server.next" && mv -Tf "$ROOT/server.next" "$ROOT/server"

if systemctl is-active --quiet xenia-server; then
  echo "Asking the world to warn players (${WARN}s), save and restart..."
  echo "$WARN" > "$ROOT/control/restart-request.tmp" && chown xenia:xenia "$ROOT/control/restart-request.tmp"
  mv -f "$ROOT/control/restart-request.tmp" "$ROOT/control/restart-request"
  PID="$(systemctl show -p MainPID --value xenia-server)"
  # wait for the game to exit by itself (countdown + save); systemd then starts the new build
  for _ in $(seq 1 $((WARN + 60))); do
    sleep 1
    [ "$(systemctl show -p MainPID --value xenia-server)" != "$PID" ] && break
  done
  if [ "$(systemctl show -p MainPID --value xenia-server)" = "$PID" ]; then
    echo "World didn't restart by itself; restarting (a clean SIGINT still saves)."
    systemctl restart xenia-server
  fi
else
  systemctl start xenia-server
fi
rm -f "$ROOT/control/restart-request"

echo "Waiting for XeniaServerReady..."
for _ in $(seq 1 120); do
  if grep -aq "XeniaServerReady" "$ROOT/saved/Logs/Xenia.log" 2>/dev/null && [ "$ROOT/saved/Logs/Xenia.log" -nt "$NEW/Xenia.sh" ]; then echo "Up: $VER"; break; fi
  sleep 2
done
# keep the newest 3 builds
ls -1dt "$ROOT"/releases/*/ | tail -n +4 | xargs -r rm -rf
