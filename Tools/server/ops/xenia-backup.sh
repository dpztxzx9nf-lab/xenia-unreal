#!/bin/bash
# Off-site copy of the Xenia world save (/opt/xenia/saved/SaveGames) to Cloudflare R2, same bucket and rclone
# config as the box's nightly backup (r2:hetzner-backups, prefix xenia/). Read-only on the live save: it copies the
# files to a temp dir first. Runs every 15 minutes from xenia-backup.timer. Never prints secrets.
#   xenia-backup.sh            upload one copy, prune remote copies older than KEEP_DAYS
#   xenia-backup.sh --verify   upload, then download it back and check it matches (restore test)
set -euo pipefail
umask 077
CONF=/etc/nightly-backup/rclone.conf
[ -f /etc/nightly-backup/backup.env ] && . /etc/nightly-backup/backup.env
BUCKET="${R2_BUCKET:-hetzner-backups}"
DEST="r2:$BUCKET/xenia"
KEEP_DAYS="${XENIA_BACKUP_KEEP_DAYS:-14}"
SRC=/opt/xenia/saved/SaveGames
STAMP=$(date -u +%Y%m%dT%H%M%SZ)
NAME="xenia-world-$STAMP.tar.gz"
WORK=$(mktemp -d /tmp/xenia-backup.XXXXXX)
trap 'rm -rf "$WORK"' EXIT
log() { echo "xenia-backup: $*"; }

[ -s "$SRC/XeniaWorld.sav" ] || { log "no world save at $SRC"; exit 1; }
mkdir -p "$WORK/SaveGames"
# copy, then re-copy if the game rewrote the file mid-copy (it saves via tmp + rename, so a copy is whole either way)
for i in 1 2 3; do
  cp -p "$SRC"/XeniaWorld.sav* "$WORK/SaveGames/" 2>/dev/null || true
  cmp -s "$SRC/XeniaWorld.sav" "$WORK/SaveGames/XeniaWorld.sav" && break
  sleep 1
done
head -c 4 "$WORK/SaveGames/XeniaWorld.sav" | grep -q GVAS || { log "world save doesn't look like an Unreal save; not uploading"; exit 1; }
(cd "$WORK/SaveGames" && sha256sum XeniaWorld.sav* > SHA256SUMS)
tar -C "$WORK" -czf "$WORK/$NAME" SaveGames
rclone --config "$CONF" copyto "$WORK/$NAME" "$DEST/$NAME" --s3-no-check-bucket -q
rclone --config "$CONF" copyto "$WORK/$NAME" "$DEST/latest.tar.gz" --s3-no-check-bucket -q
log "uploaded $DEST/$NAME ($(du -h "$WORK/$NAME" | cut -f1))"
rclone --config "$CONF" delete "$DEST" --min-age "${KEEP_DAYS}d" --include 'xenia-world-*.tar.gz' -q || log "prune failed"

if [ "${1:-}" = "--verify" ]; then
  mkdir -p "$WORK/restore"
  rclone --config "$CONF" copyto "$DEST/$NAME" "$WORK/restore/$NAME" -q
  tar -C "$WORK/restore" -xzf "$WORK/restore/$NAME"
  (cd "$WORK/restore/SaveGames" && sha256sum -c --quiet SHA256SUMS) && cmp -s "$WORK/restore/SaveGames/XeniaWorld.sav" "$WORK/SaveGames/XeniaWorld.sav" \
    && log "restore test OK: downloaded $NAME, checksums match, $(stat -c %s "$WORK/restore/SaveGames/XeniaWorld.sav") bytes" \
    || { log "restore test FAILED"; exit 1; }
fi
