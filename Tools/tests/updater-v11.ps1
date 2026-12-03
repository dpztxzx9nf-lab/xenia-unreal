# v0.11 updater check (no game needed): the updater must leave the install folder, wait for the game, and retry the
# folder swap while something still has the folder open. Uses a throwaway folder under %TEMP%; touches nothing else.
param([string]$Script = (Join-Path $PSScriptRoot '..\handoff\XeniaUpdate.ps1'))
$ErrorActionPreference = 'Stop'
$e = Join-Path $env:TEMP ("xenia-upd-v11-" + (Get-Date -Format HHmmss))
$inst = "$e\Xenia"; $pkg = "$e\pkg"; $saved = "$e\Saved"
New-Item -ItemType Directory -Force $inst, "$pkg\Xenia", $saved | Out-Null
$ping = Join-Path $env:SystemRoot 'System32\PING.EXE'
Copy-Item $ping "$inst\Xenia.exe"; Set-Content "$inst\OLD-0.10.txt" 'old'
Copy-Item $Script "$inst\XeniaUpdate.ps1"                       # the old way: the script sits in the game folder
Copy-Item $ping "$pkg\Xenia\Xenia.exe"; Set-Content "$pkg\Xenia\NEW-0.11.txt" 'new'
Copy-Item $ping "$pkg\Xenia.exe"
Compress-Archive -Path "$pkg\*" -DestinationPath "$e\Xenia.zip"
(Get-FileHash -Algorithm SHA256 "$e\Xenia.zip").Hash.ToLower() + '  Xenia.zip' | Set-Content "$e\Xenia.zip.sha256"
# the "game": runs from the install folder for ~6 s
$game = Start-Process "$inst\Xenia.exe" -ArgumentList '-n','7','127.0.0.1' -WorkingDirectory $inst -WindowStyle Hidden -PassThru
# the v0.10 failure: some other process sitting in the folder (cwd lock) for ~14 s after the game is gone
$lock = Start-Process cmd.exe -ArgumentList '/c','ping -n 15 127.0.0.1 >nul' -WorkingDirectory $inst -WindowStyle Hidden -PassThru
$t0 = Get-Date
$p = Start-Process powershell.exe -WorkingDirectory $inst -WindowStyle Hidden -PassThru -ArgumentList @(
  '-NoProfile','-ExecutionPolicy','Bypass','-File',"`"$inst\XeniaUpdate.ps1`"",'-InstallDir',"`"$inst`"",
  '-ZipUrl',"`"$e\Xenia.zip`"",'-ShaUrl',"`"$e\Xenia.zip.sha256`"",'-Tag','v0.11','-Mode','All','-WaitPid',$game.Id,
  '-SavedDir',"`"$saved`"",'-NoLaunch','-DevLocal')
$p.WaitForExit(240000) | Out-Null
$secs = [int]((Get-Date) - $t0).TotalSeconds
$log = Get-Content "$saved\Logs\XeniaUpdate.log" -Raw -ErrorAction SilentlyContinue
$res = @()
function V($n, $c, $d) { $script:res += ("{0} {1} {2}" -f $n, $(if ($c) { 'PASS' } else { 'FAIL' }), $d) }
V 'exit_ok' ($p.ExitCode -eq 0) "exit=$($p.ExitCode) after ${secs}s"
V 'moved_out_of_game_folder' ($log -match 'moving the updater out of the game folder') ''
V 'waited_for_the_game' ($game.HasExited) ''
V 'retried_while_folder_busy' ($log -match 'retry|busy|in use') ''
V 'new_files_in_place' ((Test-Path "$inst\Xenia\NEW-0.11.txt") -and -not (Test-Path "$inst\OLD-0.10.txt")) ''
V 'no_leftovers' (-not (Test-Path "$inst.next") -and -not (Test-Path "$inst.prev")) ''
V 'installed_logged' ($log -match 'installed v0\.11') ''
$res
"--- log"; $log
"UPDV11 pass=$(@($res | ? { $_ -match ' PASS' }).Count) fail=$(@($res | ? { $_ -match ' FAIL' }).Count)"
try { Stop-Process -Id $lock.Id -Force -ErrorAction SilentlyContinue } catch {}
Start-Sleep 1; Remove-Item $e -Recurse -Force -ErrorAction SilentlyContinue
