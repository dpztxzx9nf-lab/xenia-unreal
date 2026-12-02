#!/bin/bash
# Bring back a Xenia world save from R2 (see xenia-backup.sh).
#   xenia-restore.sh list                 show the off-site copies
#   xenia-restore.sh fetch [NAME] [DIR]   download one (default latest) into DIR (default /opt/xenia/restore/<name>) and verify it
#   xenia-restore.sh apply DIR            stop the world, keep the current save as SaveGames.before-restore-<time>, put DIR's save in, start
# "apply" is the only step that touches the live save, and it keeps the old one next to it.
set -euo pipefail
CONF=/etc/nightly-backup/rclone.conf
[ -f /etc/nightly-backup/backup.env ] && . /etc/nightly-backup/backup.env
DEST="r2:${R2_BUCKET:-hetzner-backups}/xenia"
case "${1:-}" in
  list) rclone --config "$CONF" lsl "$DEST" | sort -k2,3 | tail -n 40 ;;
  fetch)
    NAME="${2:-latest.tar.gz}"; DIR="${3:-/opt/xenia/restore/${NAME%.tar.gz}}"
    mkdir -p "$DIR"; rclone --config "$CONF" copyto "$DEST/$NAME" "$DIR/$NAME" -q
    tar -C "$DIR" -xzf "$DIR/$NAME"
    (cd "$DIR/SaveGames" && sha256sum -c --quiet SHA256SUMS) && head -c 4 "$DIR/SaveGames/XeniaWorld.sav" | grep -q GVAS
    echo "fetched and verified: $DIR/SaveGames"; ls -l "$DIR/SaveGames" ;;
  apply)
    DIR="${2:?usage: xenia-restore.sh apply DIR}"; [ -s "$DIR/SaveGames/XeniaWorld.sav" ] || { echo "no save in $DIR"; exit 1; }
    T=$(date +%Y%m%d-%H%M%S)
    systemctl stop xenia-server
    cp -a /opt/xenia/saved/SaveGames "/opt/xenia/saved/SaveGames.before-restore-$T"
    install -o xenia -g xenia -m 644 "$DIR/SaveGames/XeniaWorld.sav" /opt/xenia/saved/SaveGames/XeniaWorld.sav
    systemctl start xenia-server
    echo "restored; previous save kept in /opt/xenia/saved/SaveGames.before-restore-$T" ;;
  *) echo "usage: xenia-restore.sh list | fetch [NAME] [DIR] | apply DIR"; exit 2 ;;
esac
