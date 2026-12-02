#!/bin/sh
# Read-only Xenia health snapshot. Never restarts anything, never prints secrets.
#   xenia-status.sh           human summary
#   xenia-status.sh --line    one log line
#   xenia-status.sh --append  append that line to /opt/xenia/saved/health.log
set -eu

ROOT=/opt/xenia
SAVED=$ROOT/saved
HEALTH=$SAVED/health.log
STATE=$SAVED/health.state
GAMELOG=$SAVED/Logs/Xenia.log
UNIT=xenia-server
MODE=${1:-}

# --- collect ---
now_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)
now_epoch=$(date +%s)

active=$(systemctl is-active "$UNIT" 2>/dev/null || echo unknown)
sub=$(systemctl show -p SubState --value "$UNIT" 2>/dev/null || echo unknown)
nrestarts=$(systemctl show -p NRestarts --value "$UNIT" 2>/dev/null || echo 0)
start_ts=$(systemctl show -p ExecMainStartTimestamp --value "$UNIT" 2>/dev/null || echo)
mem_cur=$(systemctl show -p MemoryCurrent --value "$UNIT" 2>/dev/null || echo 0)
mem_peak=$(systemctl show -p MemoryPeak --value "$UNIT" 2>/dev/null || echo 0)
mem_high=$(systemctl show -p MemoryHigh --value "$UNIT" 2>/dev/null || echo 0)
mem_max=$(systemctl show -p MemoryMax --value "$UNIT" 2>/dev/null || echo 0)

to_mb() {
  # systemd may report [not set] or empty
  case "$1" in
    ''|*[!0-9]*) echo na ;;
    *) awk -v b="$1" 'BEGIN{printf "%.0f", b/1048576}' ;;
  esac
}
cgroup_mb=$(to_mb "$mem_cur")
peak_mb=$(to_mb "$mem_peak")
high_mb=$(to_mb "$mem_high")
cap_mb=$(to_mb "$mem_max")

wrapper=$(systemctl show -p MainPID --value "$UNIT" 2>/dev/null || echo 0)
child=0
rss_kb=0
if [ -n "$wrapper" ] && [ "$wrapper" != 0 ]; then
  child=$(ps -o pid= --ppid "$wrapper" 2>/dev/null | awk 'NR==1{gsub(/ /,"",$1); print $1}')
  [ -z "$child" ] && child=$wrapper
  if [ -r "/proc/$child/status" ]; then
    rss_kb=$(awk '/^VmRSS:/ {print $2}' "/proc/$child/status")
  fi
fi
rss_mb=0
[ -n "$rss_kb" ] && [ "$rss_kb" -gt 0 ] 2>/dev/null && rss_mb=$(awk -v k="$rss_kb" 'BEGIN{printf "%.0f", k/1024}')

# CPU percent over the interval since the last snapshot (or 1s if first run)
cpu_pct=na
hz=$(getconf CLK_TCK 2>/dev/null || echo 100)
if [ -n "$child" ] && [ "$child" != 0 ] && [ -r "/proc/$child/stat" ]; then
  jiffies=$(awk '{print $14+$15}' "/proc/$child/stat")
  if [ -f "$STATE" ]; then
    # state: epoch jiffies pid
    prev_epoch=$(awk 'NR==1{print $1}' "$STATE")
    prev_j=$(awk 'NR==1{print $2}' "$STATE")
    prev_pid=$(awk 'NR==1{print $3}' "$STATE")
    if [ "$prev_pid" = "$child" ] && [ -n "$prev_epoch" ] && [ -n "$prev_j" ] && [ "$now_epoch" -gt "$prev_epoch" ]; then
      dt=$((now_epoch - prev_epoch))
      dj=$((jiffies - prev_j))
      if [ "$dt" -gt 0 ] && [ "$dj" -ge 0 ]; then
        cpu_pct=$(awk -v dj="$dj" -v dt="$dt" -v h="$hz" 'BEGIN{printf "%.1f", (dj*100)/(dt*h)}')
      fi
    fi
  fi
  if [ "$cpu_pct" = "na" ]; then
    t1=$jiffies
    sleep 1
    t2=$(awk '{print $14+$15}' "/proc/$child/stat")
    cpu_pct=$(awk -v a="$t1" -v b="$t2" -v h="$hz" 'BEGIN{printf "%.1f", (b-a)*100/h}')
    jiffies=$t2
    now_epoch=$(date +%s)
    now_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)
  fi
  # persist state (numbers only)
  umask 022
  echo "$now_epoch $jiffies $child" > "$STATE.tmp"
  mv -f "$STATE.tmp" "$STATE"
fi

load=$(awk '{printf "%s,%s,%s", $1,$2,$3}' /proc/loadavg)
avail_mb=$(awk '/MemAvailable:/ {printf "%.0f", $2/1024}' /proc/meminfo)
total_mb=$(awk '/MemTotal:/ {printf "%.0f", $2/1024}' /proc/meminfo)

port=down
ss -uln 2>/dev/null | grep -q ':7777 ' && port=up

save=$SAVED/SaveGames/XeniaWorld.sav
save_age_s=na
save_kb=na
if [ -f "$save" ]; then
  save_age_s=$((now_epoch - $(stat -c %Y "$save")))
  save_kb=$(awk -v b="$(stat -c %s "$save")" 'BEGIN{printf "%.0f", b/1024}')
fi

ready=no
ready_ver=na
last_humans=na
last_humans_at=na
handshake_mismatch=0
if [ -f "$GAMELOG" ]; then
  ready_line=$(grep 'XeniaServerReady' "$GAMELOG" 2>/dev/null | tail -n 1 || true)
  if [ -n "$ready_line" ]; then
    ready=yes
    ready_ver=$(printf '%s\n' "$ready_line" | sed -n 's/.*version=\([^ ]*\).*/\1/p')
    [ -z "$ready_ver" ] && ready_ver=yes
  fi
  humans_line=$(grep 'XeniaNet login humans=' "$GAMELOG" 2>/dev/null | tail -n 1 || true)
  if [ -n "$humans_line" ]; then
    last_humans=$(printf '%s\n' "$humans_line" | sed -n 's/.*humans=\([0-9][0-9]*\).*/\1/p')
    last_humans_at=$(printf '%s\n' "$humans_line" | sed -n 's/^\[\([^]]*\)\].*/\1/p')
  fi
  handshake_mismatch=$(grep -c 'Incompatible version' "$GAMELOG" 2>/dev/null || true)
  [ -n "$handshake_mismatch" ] || handshake_mismatch=0
fi

# Optional game-side line, once v0.7 starts logging it:
#   XeniaHealth players=2 tick_ms=12 tick_max_ms=40 frame_ms=33 mem_mb=400
health_players=na
health_tick=na
health_tick_max=na
health_frame=na
if [ -f "$GAMELOG" ]; then
  hline=$(grep 'XeniaHealth ' "$GAMELOG" 2>/dev/null | tail -n 1 || true)
  if [ -n "$hline" ]; then
    health_players=$(printf '%s\n' "$hline" | sed -n 's/.*players=\([^ ]*\).*/\1/p')
    health_tick=$(printf '%s\n' "$hline" | sed -n 's/.*tick_ms=\([^ ]*\).*/\1/p')
    health_tick_max=$(printf '%s\n' "$hline" | sed -n 's/.*tick_max_ms=\([^ ]*\).*/\1/p')
    health_frame=$(printf '%s\n' "$hline" | sed -n 's/.*frame_ms=\([^ ]*\).*/\1/p')
  fi
fi

err_n=0
if [ -f "$GAMELOG" ]; then
  err_n=$(grep -E -c 'Error:|Fatal' "$GAMELOG" 2>/dev/null || true)
  [ -n "$err_n" ] || err_n=0
fi

# uptime of this process
up=na
if [ -n "$start_ts" ]; then
  start_epoch=$(date -d "$start_ts" +%s 2>/dev/null || echo)
  if [ -n "$start_epoch" ]; then
    up_s=$((now_epoch - start_epoch))
    if [ "$up_s" -lt 120 ]; then
      up="${up_s}s"
    elif [ "$up_s" -lt 7200 ]; then
      up="$((up_s/60))m"
    else
      up="$((up_s/3600))h$(( (up_s%3600)/60 ))m"
    fi
  fi
fi

line="$now_utc status=$active ready=$ready ver=${ready_ver} up=$up rss_mb=$rss_mb cgroup_mb=$cgroup_mb peak_mb=$peak_mb cap_mb=$cap_mb cpu_pct=$cpu_pct load=$load avail_mb=$avail_mb/${total_mb} port=$port save_age_s=$save_age_s save_kb=$save_kb last_humans=$last_humans last_humans_at=$last_humans_at players=$health_players tick_ms=$health_tick tick_max_ms=$health_tick_max frame_ms=$health_frame nrestarts=$nrestarts err=$err_n handshake_mismatch=$handshake_mismatch pid=$child"

print_human() {
  echo "Xenia server health  ($now_utc)"
  echo "  service:   $active ($sub)  up $up  version $ready_ver  ready=$ready"
  echo "  memory:    rss ${rss_mb} MB   cgroup ${cgroup_mb} MB (peak ${peak_mb} MB, cap ${cap_mb} MB)"
  echo "  cpu:       ${cpu_pct}% of one core   load $load   box available ${avail_mb} / ${total_mb} MB"
  echo "  port 7777: $port"
  echo "  world:     ${save_kb} KB, last saved ${save_age_s}s ago"
  echo "  players:   last login humans=$last_humans at $last_humans_at (event log, not live)"
  echo "  health:    players=$health_players tick_ms=$health_tick tick_max_ms=$health_tick_max frame_ms=$health_frame"
  echo "  other:     nrestarts=$nrestarts  log errors=$err_n  incompatible-version handshakes=$handshake_mismatch  pid=$child"
  echo
  echo "Latest health lines are in $HEALTH"
}

rotate_if_needed() {
  [ -f "$HEALTH" ] || return 0
  # keep about 7 days of one-minute lines, plus a little headroom
  lines=$(wc -l < "$HEALTH")
  if [ "$lines" -gt 12000 ]; then
    tail -n 10080 "$HEALTH" > "$HEALTH.tmp"
    mv -f "$HEALTH.tmp" "$HEALTH"
  fi
}

case "$MODE" in
  --line) printf '%s\n' "$line" ;;
  --append)
    umask 022
    mkdir -p "$SAVED"
    printf '%s\n' "$line" >> "$HEALTH"
    rotate_if_needed
    # also drop a one-line "latest" file for a quick peek
    printf '%s\n' "$line" > "$SAVED/health.last"
    ;;
  *) print_human ;;
esac
