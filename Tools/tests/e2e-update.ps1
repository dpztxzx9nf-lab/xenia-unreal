# v0.8.1 hands-free update, end to end and entirely local. Nothing here touches C:\Projects\Xenia, GitHub or the live server.
#   a test server (the game's -XeniaServer mode) + the packaged DEVELOPMENT game installed in <work>\e2e\inst + a local
#   "releases" feed + the accounts test stand-in. No clicks, no input: the game updates, relaunches and rejoins by itself.
# Scenarios:  1 join   2 server restart, same version -> the SAME game process reconnects by itself
#             3 server restarts into a new version -> the game downloads it while you play, installs when the server goes down,
#               relaunches and rejoins (different process, new files, no clicks)
#             4 a client on the old version joins a server that is already newer -> it updates itself, relaunches, rejoins
# Prereq: .\Invoke-Package.ps1 -Config Development has produced <work>\PackagedDevelopment\Windows (the build under test).
param([string]$Work = (Split-Path (Split-Path (Split-Path $PSScriptRoot))))
$ErrorActionPreference = 'Continue'
$u = $Work; $e = "$u\e2e"; $p = "$u\Xenia"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs|Streamlabs' }) { "ABORT gaming/streaming"; exit 2 }
$ed = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'
$pkg = "$u\PackagedDevelopment\Windows"
if (-not (Test-Path "$pkg\Xenia.exe")) { "NO PACKAGED DEVELOPMENT BUILD at $pkg"; exit 1 }
$res = New-Object System.Collections.ArrayList
function Verdict($name, $ok, $detail) { $v = if ($ok) { 'PASS' } else { 'FAIL' }; $line = "E2E $v $name $detail"; $line; [void]$res.Add($line) }
$started = @()   # processes this script started (it only ever stops those)
function Stop-Mine {
  foreach ($x in $script:started) { try { if (-not $x.HasExited) { Stop-Process -Id $x.Id -Force } } catch {} }
  # the relaunched games were started by the updater script, not by us: find them by their e2e folder
  Get-CimInstance Win32_Process | ? { $_.CommandLine -and $_.CommandLine.IndexOf("$e\", [StringComparison]::OrdinalIgnoreCase) -ge 0 -and $_.ProcessId -ne $PID } | % { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
}

# ---- clean + build the sandbox
Stop-Mine
Remove-Item $e -Recurse -Force -ErrorAction SilentlyContinue
foreach ($d in 'inst', 'feed', 'control', 'user', 'user2') { New-Item -ItemType Directory -Force "$e\$d" | Out-Null }
robocopy $pkg "$e\inst" /E /NFL /NDL /NJH /NJS /NP | Out-Null
Copy-Item "$p\Tools\handoff\*" "$e\inst" -Force            # XeniaUpdate.ps1 sits next to Xenia.exe, as in the release zip
robocopy "$e\inst" "$e\old" /E /NFL /NDL /NJH /NJS /NP | Out-Null   # a second v0.8.1 install for scenario 4
# the "v0.8.2 release": the same build plus a marker file, zipped like a real release
robocopy "$e\inst" "$e\Xenia-v0.8.2" /E /NFL /NDL /NJH /NJS /NP | Out-Null
Set-Content "$e\Xenia-v0.8.2\E2E-INSTALLED-0.8.2.txt" "v0.8.2 e2e marker"
Push-Location $e; tar.exe -a -c -f "feed\Xenia-v0.8.2.zip" "Xenia-v0.8.2"; Pop-Location
Remove-Item "$e\Xenia-v0.8.2" -Recurse -Force
$h = (Get-FileHash -Algorithm SHA256 "$e\feed\Xenia-v0.8.2.zip").Hash.ToLower()
Set-Content -NoNewline -Encoding ascii "$e\feed\Xenia-v0.8.2.zip.sha256" "$h  Xenia-v0.8.2.zip`n"
function Write-Feed($file, $tag) {
  $o = @{ tag_name = $tag; assets = @(@{ name = "Xenia-$tag.zip"; browser_download_url = "http://127.0.0.1:8801/Xenia-$tag.zip" }, @{ name = "Xenia-$tag.zip.sha256"; browser_download_url = "http://127.0.0.1:8801/Xenia-$tag.zip.sha256" }) }
  ($o | ConvertTo-Json -Depth 5) | Set-Content -Encoding ascii "$e\feed\$file"
}
Write-Feed 'latest-old.json' 'v0.8.1'      # nothing newer than the installed build yet
Copy-Item "$e\feed\latest-old.json" "$e\feed\latest.json"
$node = 'C:\Program Files\nodejs\node.exe'
$mock = Start-Process $node -ArgumentList "`"$u\srvtest\mock-accounts.mjs`"", "`"$u\srvtest\ticket.key`"" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$e\mock.out" -RedirectStandardError "$e\mock.err"; $started += $mock
$feed = Start-Process $node -ArgumentList "`"$p\Tools\tests\feed-server.mjs`"", "`"$e\feed`"", '8801' -WindowStyle Hidden -PassThru -RedirectStandardOutput "$e\feed.out" -RedirectStandardError "$e\feed.err"; $started += $feed
Start-Sleep 2

# ---- the test server, restarted by this script like systemd does (RestartSec 6)
$srvVer = '0.8.1'; $srvN = 0; $srv = $null
function Start-Server {
  $script:srvN++
  $sl = "$e\server-$($script:srvN).log"
  $script:srv = Start-Process $ed -WindowStyle Hidden -PassThru -ArgumentList @("$p\Xenia.uproject", '/Game/XeniaSlice?listen', '-game', '-XeniaServer', '-port=7791', '-nullrhi', '-nosound', '-unattended', '-nosplash', "-abslog=$sl", "-XeniaControlDir=$e\control", "-XeniaTicketKeyFile=$u\srvtest\ticket.key", '-XeniaProfile=TestServer', "-XeniaTestVersion=$($script:srvVer)", '-LogCmds=LogNet Warning')
  $script:started += $script:srv
  "server #$($script:srvN) version $($script:srvVer) pid $($script:srv.Id)"
}
Start-Server
$t0 = Get-Date
while (((Get-Date) - $t0).TotalSeconds -lt 120 -and -not (Select-String "$e\server-1.log" -Pattern 'XeniaServerReady' -Quiet -ErrorAction SilentlyContinue)) { Start-Sleep 1 }
Verdict 'server_up' (Select-String "$e\server-1.log" -Pattern 'XeniaServerReady' -Quiet -ErrorAction SilentlyContinue) "after $([int]((Get-Date) - $t0).TotalSeconds) s"

# ---- helpers
function Game-Procs($dir) { @(Get-Process -ErrorAction SilentlyContinue | ? { $_.Path -and $_.Path.StartsWith($dir + '\', 'OrdinalIgnoreCase') }) }
function Game-Logs($dir) { @(Get-ChildItem $dir -Recurse -Filter '*.log' -ErrorAction SilentlyContinue | ? { $_.FullName -match '\\Saved\\Logs\\' -or $_.FullName -match '\\user' } | Sort-Object LastWriteTime) }
function Game-Text($ud) { (Get-ChildItem $ud -Recurse -Include 'Xenia*.log' -ErrorAction SilentlyContinue | ? { $_.Name -notmatch 'XeniaUpdate' } | Sort-Object LastWriteTime | % { Get-Content $_.FullName -Raw -ErrorAction SilentlyContinue }) -join "`n" }
function Count-In($text, $pat) { ([regex]::Matches($text, $pat)).Count }
function Wait-Until([scriptblock]$cond, [int]$secs) { $t = Get-Date; while (((Get-Date) - $t).TotalSeconds -lt $secs) { if (& $cond) { return $true }; Start-Sleep 1; Supervise }; return $false }
function Supervise { if ($script:srv -and $script:srv.HasExited -and $script:srvAuto) { Start-Sleep 6; Start-Server | Out-Null } }
$srvAuto = $true
$ver1 = '-XeniaTestVersion=0.8.1'
$common = @('-nullrhi', '-nosound', '-unattended', '-nosplash', '-XeniaUpdateTest', '-XeniaUpdateEvery=15', '-XeniaServerAddr=127.0.0.1:7791', '-XeniaAccountsApi=http://127.0.0.1:8799', '-XeniaProfile=TestE2E')

# ================= scenario 1: join (the game signs in through the test accounts service, then JOIN XENIA, unattended)
$c1 = Start-Process "$e\inst\Xenia.exe" -WindowStyle Hidden -PassThru -WorkingDirectory "$e\inst" -ArgumentList ($common + @($ver1, '-XeniaUpdateFeed=http://127.0.0.1:8801/latest.json', '-XeniaServerTest=e2e@example.com,E2EPlayer', "-userdir=$e\user")); $started += $c1
$ok = Wait-Until { (Count-In (Game-Text "$e\user") 'XeniaRejoin joined the server') -ge 1 } 150
Verdict 's1_join' $ok "client joined the server (build 0.8.1)"
$pidsBefore = (Game-Procs "$e\inst" | % Id) -join ','
"client pids: $pidsBefore"

# ================= scenario 2: restart with no new version -> same process reconnects by itself
Set-Content "$e\control\restart-request" "14"
$ok = Wait-Until { (Count-In (Game-Text "$e\user") 'XeniaRejoin joined the server') -ge 2 } 200
$txt = Game-Text "$e\user"
$pidsAfter = (Game-Procs "$e\inst" | % Id) -join ','
Verdict 's2_reconnected_by_itself' $ok "joins=$(Count-In $txt 'XeniaRejoin joined the server') attempts=$(Count-In $txt 'XeniaRejoin attempt') restartReachedZero=$(Count-In $txt 'restart reached zero')"
Verdict 's2_same_process_no_update' ($pidsBefore -eq $pidsAfter -and (Count-In $txt 'XeniaUpdate applying') -eq 0) "pids $pidsBefore -> $pidsAfter"

# ================= scenario 3: server restarts into v0.8.2 (released while the player is in the game)
Write-Feed 'latest.json' 'v0.8.2'
$ok = Wait-Until { (Count-In (Game-Text "$e\user") 'XeniaUpdate v0\.8\.2 downloaded and verified') -ge 1 } 90
Verdict 's3_downloaded_while_playing' $ok "background download + sha256 verified, game still running pids=$((Game-Procs "$e\inst" | % Id) -join ',')"
Verdict 's3_not_interrupted' ((Game-Procs "$e\inst" | % Id) -join ',' -eq $pidsBefore -and (Count-In (Game-Text "$e\user") 'XeniaUpdate applying') -eq 0) 'no update until the server goes down'
$srvVer = '0.8.2'
Set-Content "$e\control\restart-request" "20"
$ok = Wait-Until { (Test-Path "$e\inst\E2E-INSTALLED-0.8.2.txt") } 150
Verdict 's3_files_swapped' $ok 'marker file from the v0.8.2 release is in the install folder'
$ok2 = Wait-Until { (Count-In (Game-Text "$e\user") 'XeniaRejoin joined the server \(version 0\.8\.2\)') -ge 1 } 200
$pidsNew = (Game-Procs "$e\inst" | % Id) -join ','
Verdict 's3_relaunched_and_rejoined' ($ok2 -and $pidsNew -ne $pidsBefore -and $pidsNew -ne '') "pids $pidsBefore -> $pidsNew, joined the 0.8.2 server"
$ut = (Get-ChildItem "$e\user" -Recurse -Filter 'XeniaUpdate.log' -ErrorAction SilentlyContinue | % { Get-Content $_.FullName -Raw }) -join "`n"
Verdict 's3_script_log' ($ut -match 'downloaded .* checksum OK' -and $ut -match 'installed v0\.8\.2') 'script log shows checksum OK + installed'

# ================= scenario 4: an old client joins a server that is already on a newer version
$c2 = Start-Process "$e\old\Xenia.exe" -WindowStyle Hidden -PassThru -WorkingDirectory "$e\old" -ArgumentList ($common + @($ver1, '-XeniaUpdateFeed=http://127.0.0.1:8801/late.json', '-XeniaServerTest=e2e2@example.com,E2EPlayerTwo', "-userdir=$e\user2")); $started += $c2
$ok = Wait-Until { (Count-In (Game-Text "$e\user2") 'XeniaRejoin joined the server \(version 0\.8\.1\)') -ge 1 } 150
Verdict 's4_old_client_joined' $ok 'v0.8.1 client in the game with the server on 0.8.2'
$ok = Wait-Until { (Count-In (Game-Text "$e\user2") 'the server is on 0\.8\.2') -ge 1 } 30
Verdict 's4_server_newer_noticed' $ok 'client saw the server announce a newer version'
New-Item -ItemType File "$e\feed\late.go" -Force | Out-Null      # the release lands in the feed now
$ok = Wait-Until { (Test-Path "$e\old\E2E-INSTALLED-0.8.2.txt") } 120
Verdict 's4_updated_itself' $ok 'marker file in the old client install'
$ok = Wait-Until { (Count-In (Game-Text "$e\user2") 'XeniaRejoin joined the server \(version 0\.8\.2\)') -ge 1 } 150
Verdict 's4_rejoined' $ok 'relaunched and joined the 0.8.2 server with no clicks'

# ---- summary + cleanup (only what this script started)
$srvAuto = $false
$stext = (1..$srvN | % { Get-Content "$e\server-$_.log" -Raw -ErrorAction SilentlyContinue }) -join "`n"
"server sign-ins: $(Count-In $stext 'XeniaServer \w+ signed in')   restarts requested: $(Count-In $stext 'restart requested')   saved before exit: $(Count-In $stext 'XeniaServer restarting now \(world saved\)')"
Stop-Mine
"E2E SUMMARY pass=$(@($res | ? { $_ -match ' PASS ' }).Count) fail=$(@($res | ? { $_ -match ' FAIL ' }).Count)"
$res | Set-Content "$e\result.txt"
"E2EDONE"
