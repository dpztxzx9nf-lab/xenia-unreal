# Headless server budget test: starts the game as the always-on server (the same arguments run-server.sh gives the
# live Linux box, -nullrhi -nosound -XeniaServer, own save slot and port), joins -Players headless clients to it, and
# FAILS if
#   - it does not log XeniaServerReady within -ReadyLimitS (60 s), or
#   - the players have not all joined within -JoinLimitS, or are not standing on ground at the end, or
#   - the server's peak memory (working set, the RSS the box's cgroup counts) goes over -LimitMB (1024 MB),
# measured from launch through -SettleS seconds after the last player joined (the server builds ground only around
# players, so an empty server is not the real load).
# The clients sign in with tickets signed by a throwaway key generated in Saved\ServerMemTest for this run only (never
# the live key; that folder is git-ignored).
# The live server is a Linux build; this runs the Win64 Development package of the same code, which is what this laptop
# can run (no WSL). Nothing here touches the live server, its keys or the release.
#   .\server-memory.ps1 -Package      package Win64 Development into Xenia\Packaged\servertest first, then test
#   .\server-memory.ps1               test the package already there
#   .\server-memory.ps1 -Players 0    empty server only
param([switch]$Package, [int]$LimitMB = 1024, [int]$ReadyLimitS = 60, [int]$SettleS = 60, [int]$Port = 17797,
  [int]$Players = 2, [int]$JoinLimitS = 120)
$ErrorActionPreference = 'Continue'
$p = Split-Path (Split-Path $PSScriptRoot)               # Xenia project folder
$pkg = "$p\Packaged\servertest"
$work = "$p\Saved\ServerMemTest"
if (Get-Process | ? { $_.ProcessName -match '^(Fortnite|obs|Streamlabs)' }) { "ABORT gaming/streaming"; exit 2 }
if ($Package) {
  if (Get-Process | ? { $_.ProcessName -match '^(UnrealEditor|AutomationTool|UnrealBuildTool)' }) { "ABORT unreal busy"; exit 3 }
  $t0 = Get-Date
  & 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat' BuildCookRun "-project=$p\Xenia.uproject" -platform=Win64 -clientconfig=Development -noP4 -build -cook -stage -pak -iostore -archive "-archivedirectory=$pkg" -map=/Game/XeniaSlice -unattended -utf8output -nocompileeditor -forcerecook=false *> "$p\Packaged\uat_servertest.log"
  "package exit=$LASTEXITCODE seconds=$([int]((Get-Date) - $t0).TotalSeconds)"
}
$exe = "$pkg\Windows\Xenia\Binaries\Win64\Xenia.exe"
if (-not (Test-Path $exe)) { "SERVERMEM FAIL no_package $exe (run with -Package)"; exit 1 }
Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $work | Out-Null
$log = "$work\server.log"

# throwaway ticket key for this run, and one signed ticket per player (the format XeniaTicket::Check reads)
$hex = { param($bytes) ($bytes | % { $_.ToString('x2') }) -join '' }
$keyBytes = New-Object byte[] 32; [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($keyBytes)
$key = & $hex $keyBytes
[IO.File]::WriteAllText("$work\ticket.key", $key)
$exp = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() + 3600
$hmac = New-Object Security.Cryptography.HMACSHA1 (, [Text.Encoding]::UTF8.GetBytes($key))
$tickets = @(for ($i = 1; $i -le $Players; $i++) {
  $body = "v1.memtest$i.$exp." + (& $hex ([Text.Encoding]::UTF8.GetBytes("MemBot$i")))
  "$body." + (& $hex $hmac.ComputeHash([Text.Encoding]::UTF8.GetBytes($body)))
})

$argList = @('/Game/XeniaSlice?listen', '-XeniaServer', "-port=$Port", '-XeniaProfile=ServerMemTest', "-XeniaControlDir=$work",
  "-XeniaTicketKeyFile=$work\ticket.key", '-nullrhi', '-nosound', '-unattended', '-nosplash', '-log', "-abslog=$log", '-NoVerifyGC',
  '-ExecCmds=t.MaxFPS 30')
$sw = [Diagnostics.Stopwatch]::StartNew()
$proc = Start-Process -FilePath $exe -ArgumentList $argList -PassThru -WindowStyle Hidden
$clients = @()
$peakWS = 0L; $peakPriv = 0L; $readyS = -1.0; $wsAtReady = 0L; $joinedS = -1.0; $joined = 0
try {
  while ($true) {
    Start-Sleep -Milliseconds 250
    $proc.Refresh()
    if ($proc.HasExited) { break }
    $peakWS = [Math]::Max($peakWS, $proc.PeakWorkingSet64); $peakPriv = [Math]::Max($peakPriv, $proc.PrivateMemorySize64)
    $t = $sw.Elapsed.TotalSeconds
    if ($readyS -lt 0 -and (Test-Path $log) -and (Select-String -Path $log -Pattern 'XeniaServerReady' -SimpleMatch -Quiet)) {
      $readyS = $t; $wsAtReady = $proc.WorkingSet64
      for ($i = 1; $i -le $Players; $i++) {
        $clients += Start-Process -FilePath $exe -PassThru -WindowStyle Hidden -ArgumentList @("127.0.0.1:${Port}?XT=$($tickets[$i - 1])",
          "-XeniaProfile=ServerMemBot$i", '-XeniaNoUpdate', '-nullrhi', '-nosound', '-unattended', '-nosplash', '-log',
          "-abslog=$work\client$i.log", '-ExecCmds=t.MaxFPS 15')
      }
    }
    if ($readyS -lt 0 -and $t -gt $ReadyLimitS + 30) { break }                                       # hung: stop waiting
    if ($readyS -ge 0 -and $joinedS -lt 0) {
      $joined = @(Select-String -Path $log -Pattern 'XeniaServer MemBot\d+ signed in').Count
      if ($joined -ge $Players) { $joinedS = $t }
      elseif ($t -gt $readyS + $JoinLimitS) { break }                                                 # players never got in
    }
    if ($joinedS -ge 0 -and $t -gt $joinedS + $SettleS) { break }
    if ($peakWS -gt 3GB) { break }                                                                    # runaway: no point watching
  }
} finally {
  foreach ($c in $clients) { if (-not $c.HasExited) { Stop-Process -Id $c.Id -Force -ErrorAction SilentlyContinue } }
  if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
}
$mb = { param($b) [int]($b / 1MB) }
$exited = $proc.HasExited -and $readyS -lt 0
$okReady = $readyS -ge 0 -and $readyS -le $ReadyLimitS
$okJoin = $joinedS -ge 0
$okMem = $peakWS -gt 0 -and $peakWS -le $LimitMB * 1MB
$stats = if (Test-Path $log) { (Select-String -Path $log -Pattern 'XeniaServerMem' | Select-Object -Last 1).Line } else { '' }
"SERVERMEM {0} ready_s={1:N1} (limit {2})" -f ($(if ($okReady) { 'PASS' } else { 'FAIL' })), $readyS, $ReadyLimitS
"SERVERMEM {0} players_joined={1}/{2} join_s={3:N1}" -f ($(if ($okJoin) { 'PASS' } else { 'FAIL' })), $joined, $Players, $(if ($okJoin) { $joinedS - $readyS } else { -1 })
"SERVERMEM {0} peak_mb={1} (limit {2}) ws_at_ready_mb={3} peak_private_mb={4} watched_s={5:N0}" -f ($(if ($okMem) { 'PASS' } else { 'FAIL' })), (& $mb $peakWS), $LimitMB, (& $mb $wsAtReady), (& $mb $peakPriv), $sw.Elapsed.TotalSeconds
if ($stats) { "  last $($stats.Substring([Math]::Max(0, $stats.IndexOf('XeniaServerMem'))))" }
# the players must be standing on ground the lean server built for them, not falling through the world
$okGround = $Players -le 0 -or ($stats -match "players=$Players grounded=$Players(\s|$)")
"SERVERMEM {0} players_on_ground ({1})" -f ($(if ($okGround) { 'PASS' } else { 'FAIL' })), $(if ($stats -match 'players=\d+ grounded=\d+') { $Matches[0] } else { 'no count logged' })
if ($exited) { "SERVERMEM FAIL server exited before ready (see $log)" }
"  log: $log"
if ($okReady -and $okJoin -and $okMem -and $okGround) { "SERVERMEM DONE PASS"; exit 0 } else { "SERVERMEM DONE FAIL"; exit 1 }
