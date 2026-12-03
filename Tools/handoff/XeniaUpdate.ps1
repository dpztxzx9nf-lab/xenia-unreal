# Xenia automatic update. Xenia starts this script itself; nobody runs it by hand.
#   -Mode Prefetch  (v0.8.1+) while you play: download the new release, check its SHA-256 against the release's
#                   .sha256 file and unpack it next to your saves. Nothing in the game folder is touched.
#   -Mode Apply     (v0.8.1+) when the server goes down for the update (or Xenia is on its menu): close the running
#                   game if it is still open, install the prefetched build into a staging folder, swap it in, and
#                   start Xenia again with -XeniaRejoin so it joins by itself. A failed copy never relaunches (that
#                   used to start a second copy of the still-running game).
#   -Mode All       (default; what v0.7/v0.8 do) download + check + close + swap + start Xenia, in one go.
# Your progress isn't in this folder (it's on the server and in %LOCALAPPDATA%\Xenia), so nothing of yours is touched.
# Log: <saved folder>\Logs\XeniaUpdate.log  (usually %LOCALAPPDATA%\Xenia\Saved\Logs\XeniaUpdate.log)
param(
  [Parameter(Mandatory=$true)][string]$InstallDir,
  [Parameter(Mandatory=$true)][string]$ZipUrl,
  [Parameter(Mandatory=$true)][string]$ShaUrl,
  [string]$Tag = 'new',
  [int]$WaitPid = 0,
  [ValidateSet('All','Prefetch','Apply')][string]$Mode = 'All',
  [string]$SavedDir = '',      # the game's Saved folder (the game passes it); default %LOCALAPPDATA%\Xenia\Saved
  [string]$ArgsFile = '',      # a text file with the command line to start the new Xenia with (e.g. -XeniaRejoin)
  [switch]$NoLaunch,
  [switch]$DevLocal            # testing only: allow local files / a local test feed instead of the official download links
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
if (-not $SavedDir) { $SavedDir = Join-Path $env:LOCALAPPDATA 'Xenia\Saved' }
$logDir = Join-Path $SavedDir 'Logs'
New-Item -ItemType Directory -Force $logDir | Out-Null
$log = Join-Path $logDir 'XeniaUpdate.log'
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') [$Mode] $m" | Add-Content -Path $log -Encoding UTF8 }
# Only the official Xenia releases are ever downloaded (GitHub serves the files from its own download host after a redirect).
$Official = 'https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/'
function Fetch($url, $out) {
  if ($url -match '^[A-Za-z]:\\' -or $url -match '^file:' -or $url -match '^http://127\.0\.0\.1[:/]') {
    if (-not $DevLocal) { throw "refusing a local file outside test mode: $url" }
    if ($url -match '^http://') { Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $out; return }
    Copy-Item ($url -replace '^file:///?', '') $out -Force; return
  }
  if (-not $url.StartsWith($Official, [System.StringComparison]::Ordinal) -or $url -match '\.\.' -or $url -match '@') { throw "refusing a download that isn't an official Xenia release: $url" }
  $curl = Join-Path $env:SystemRoot 'System32\curl.exe'
  if (Test-Path $curl) { & $curl -L --proto '=https' --proto-redir '=https' --max-redirs 5 --fail --silent --show-error --retry 3 -o $out $url; if ($LASTEXITCODE -ne 0) { throw "download failed ($LASTEXITCODE): $url" } }
  else { Invoke-WebRequest -UseBasicParsing -MaximumRedirection 5 -Uri $url -OutFile $out }
}

$InstallDir = $InstallDir.TrimEnd('\')
# v0.11: never run from inside the install folder, and never sit in it. If this copy lives in the game folder
# (an older game started it, or someone ran it by hand), copy it to %TEMP%\XeniaUpdater and run that copy instead.
$runDir = Join-Path $env:TEMP 'XeniaUpdater'
New-Item -ItemType Directory -Force $runDir | Out-Null
Set-Location -LiteralPath $runDir
[Environment]::CurrentDirectory = $runDir
$me = $PSCommandPath
if ($me -and $me.StartsWith($InstallDir + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
  $copy = Join-Path $runDir ("XeniaUpdate-{0}.ps1" -f $PID)
  Copy-Item -LiteralPath $me -Destination $copy -Force
  $pass = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-WindowStyle', 'Hidden', '-File', ('"{0}"' -f $copy))
  foreach ($k in $PSBoundParameters.Keys) {
    $v = $PSBoundParameters[$k]
    if ($v -is [System.Management.Automation.SwitchParameter]) { if ($v) { $pass += "-$k" } }
    else { $pass += "-$k"; $pass += ('"{0}"' -f $v) }
  }
  Say "moving the updater out of the game folder to $copy"
  $p = Start-Process -FilePath 'powershell.exe' -ArgumentList $pass -WorkingDirectory $runDir -WindowStyle Hidden -PassThru
  $p.WaitForExit()
  exit $p.ExitCode
}
# old runner copies from earlier updates
Get-ChildItem $runDir -Filter 'XeniaUpdate-*.ps1' -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -lt (Get-Date).AddDays(-2) } | Remove-Item -Force -ErrorAction SilentlyContinue

# rename with retries and backoff: antivirus, the indexer or a closing game can hold the folder for a few seconds
function Rename-Retry([string]$Path, [string]$NewName) {
  $delay = 1
  for ($i = 1; $i -le 8; $i++) {
    try { Rename-Item -LiteralPath $Path -NewName $NewName -ErrorAction Stop; return }
    catch {
      if ($i -eq 8) { throw }
      Say ("folder busy ({0}); retry {1} in {2}s" -f $_.Exception.Message, $i, $delay)
      Start-Sleep -Seconds $delay
      $delay = [Math]::Min($delay * 2, 8)
    }
  }
}
$safeTag = ($Tag -replace '[^0-9A-Za-z.\-]', '_')
$updRoot = Join-Path $SavedDir 'Update'
$stage = Join-Path $updRoot "stage-$safeTag"      # holds x\ (the unpacked release) and ready.ok once it is downloaded and verified
$ok = $false

function Get-XeniaInstallProcesses {
  Get-Process -ErrorAction SilentlyContinue | Where-Object {
    $_.Id -ne $PID -and $_.Path -and $_.Path.StartsWith($InstallDir + '\', [System.StringComparison]::OrdinalIgnoreCase)
  }
}

# Close only Xenia processes that are running from this install folder. Graceful first, then forced after a timeout.
function Stop-XeniaInstall {
  $left = @(Get-XeniaInstallProcesses)
  if ($left.Count -eq 0) { return }
  Say ("closing {0} running process(es) in the install folder" -f $left.Count)
  foreach ($p in $left) {
    try { $p.CloseMainWindow() | Out-Null } catch {}
  }
  for ($i = 0; $i -lt 20 -and @(Get-XeniaInstallProcesses).Count -gt 0; $i++) { Start-Sleep 1 }
  $left = @(Get-XeniaInstallProcesses)
  if ($left.Count -gt 0) {
    Say ("forcing close of {0} process(es) still running" -f $left.Count)
    foreach ($p in $left) {
      try { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } catch {}
    }
    for ($i = 0; $i -lt 10 -and @(Get-XeniaInstallProcesses).Count -gt 0; $i++) { Start-Sleep 1 }
  }
  $left = @(Get-XeniaInstallProcesses)
  if ($left.Count -gt 0) {
    $ids = ($left | ForEach-Object { $_.Id }) -join ','
    throw "the game is still running (pids $ids); will not copy over it"
  }
}

function Install-Swap {
  param([string]$Src)
  $next = $InstallDir + '.next'
  $prev = $InstallDir + '.prev'
  if (Test-Path $next) { Remove-Item $next -Recurse -Force -ErrorAction SilentlyContinue }
  New-Item -ItemType Directory -Force $next | Out-Null
  foreach ($d in 'Engine', 'Xenia') {
    if (Test-Path (Join-Path $Src $d)) {
      robocopy (Join-Path $Src $d) (Join-Path $next $d) /MIR /XD Saved /R:2 /W:2 /NFL /NDL /NJH /NJS /NP | Out-Null
      if ($LASTEXITCODE -ge 8) { throw "staging copy failed for $d (robocopy $LASTEXITCODE)" }
    }
  }
  robocopy $Src $next /LEV:1 /R:2 /W:2 /NFL /NDL /NJH /NJS /NP | Out-Null
  if ($LASTEXITCODE -ge 8) { throw "staging copy failed (robocopy $LASTEXITCODE)" }
  if (-not (Test-Path (Join-Path $next 'Xenia.exe'))) { throw 'staging folder has no Xenia.exe' }
  # keep the player's Saved folder if one was sitting in the install dir
  if ((Test-Path (Join-Path $InstallDir 'Saved')) -and -not (Test-Path (Join-Path $next 'Saved'))) {
    Copy-Item (Join-Path $InstallDir 'Saved') (Join-Path $next 'Saved') -Recurse -ErrorAction SilentlyContinue
  }
  if (Test-Path $prev) { Remove-Item $prev -Recurse -Force -ErrorAction SilentlyContinue }
  Rename-Retry $InstallDir (Split-Path $prev -Leaf)
  try {
    Rename-Retry $next (Split-Path $InstallDir -Leaf)
  } catch {
    try { Rename-Retry $prev (Split-Path $InstallDir -Leaf) } catch {}
    throw "could not swap in the new build: $($_.Exception.Message)"
  }
  Remove-Item $prev -Recurse -Force -ErrorAction SilentlyContinue
}

# download + verify + unpack into $stage (skipped when this release is already staged and verified)
function Prepare-Stage {
  $readyFile = Join-Path $stage 'ready.ok'
  if ((Test-Path $readyFile) -and (Test-Path (Join-Path $stage 'x')) -and ((Get-Content $readyFile -Raw) -match [regex]::Escape($Tag))) {
    if (Get-ChildItem (Join-Path $stage 'x') -Recurse -Depth 2 -Filter 'Xenia.exe' -ErrorAction SilentlyContinue | Select-Object -First 1) { Say "$Tag already downloaded and verified"; return }
  }
  # other releases' leftovers go first (disk space)
  Get-ChildItem $updRoot -Directory -Filter 'stage-*' -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne "stage-$safeTag" } | Remove-Item -Recurse -Force -ErrorAction SilentlyContinue
  Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
  New-Item -ItemType Directory -Force $stage | Out-Null
  $zip = Join-Path $stage 'Xenia.zip'; $shaFile = Join-Path $stage 'Xenia.zip.sha256'
  Fetch $ShaUrl $shaFile
  $want = ([regex]::Match((Get-Content $shaFile -Raw), '[0-9a-fA-F]{64}')).Value
  if (-not $want) { throw 'the .sha256 file has no checksum' }
  Fetch $ZipUrl $zip
  $got = (Get-FileHash -Algorithm SHA256 $zip).Hash
  if ($got -ine $want) { Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue; throw "checksum mismatch: got $got want $want" }
  Say "downloaded $([math]::Round((Get-Item $zip).Length / 1MB)) MB, checksum OK ($got)"
  $x = Join-Path $stage 'x'; New-Item -ItemType Directory -Force $x | Out-Null
  $tar = Join-Path $env:SystemRoot 'System32\tar.exe'
  if (Test-Path $tar) { & $tar -xf $zip -C $x; if ($LASTEXITCODE -ne 0) { throw "unzip failed ($LASTEXITCODE)" } } else { Expand-Archive $zip -DestinationPath $x -Force }
  Remove-Item $zip -Force -ErrorAction SilentlyContinue
  if (-not (Get-ChildItem $x -Recurse -Depth 2 -Filter 'Xenia.exe' | Select-Object -First 1)) { throw 'the zip has no Xenia.exe' }
  Set-Content -Path (Join-Path $stage 'ready.ok') -Value "$Tag $got" -Encoding ascii
  Say "unpacked $Tag"
}

try {
  Say "start: update to $Tag into $InstallDir"
  if (-not (Test-Path (Join-Path $InstallDir 'Xenia.exe'))) { throw "no Xenia.exe in $InstallDir" }
  New-Item -ItemType Directory -Force $updRoot | Out-Null
  Prepare-Stage
  if ($Mode -eq 'Prefetch') { Say "prefetch done"; exit 0 }
  $src = (Get-ChildItem (Join-Path $stage 'x') -Recurse -Depth 2 -Filter 'Xenia.exe' | Select-Object -First 1).Directory.FullName
  if ($WaitPid -gt 0) { try { Wait-Process -Id $WaitPid -Timeout 90 -ErrorAction SilentlyContinue } catch {} }
  # wait for every process from the install folder (the game and its launcher) to be gone, then a moment for handles
  for ($i = 0; $i -lt 30 -and @(Get-XeniaInstallProcesses).Count -gt 0; $i++) { Start-Sleep 1 }
  # the game usually closes itself; if it is still running, this script closes it (graceful, then forced)
  Stop-XeniaInstall
  Start-Sleep -Seconds 2
  Install-Swap -Src $src
  Say "installed $Tag"
  $ok = $true
} catch {
  Say "FAILED: $($_.Exception.Message)"
  if ($Mode -eq 'Prefetch') { exit 1 }
}
if ($Mode -ne 'Prefetch' -and $ok) { Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue }
# Only relaunch after a successful install. A failed copy must not start a second game over the old one.
if ($ok -and -not $NoLaunch) {
  $launchArgs = '-XeniaRejoin'
  if ($ArgsFile -and (Test-Path $ArgsFile)) {
    $fromFile = (Get-Content $ArgsFile -Raw).Trim()
    if ($fromFile) { $launchArgs = $fromFile }
  }
  Say "starting Xenia $launchArgs"
  Start-Process -FilePath (Join-Path $InstallDir 'Xenia.exe') -WorkingDirectory $InstallDir -ArgumentList $launchArgs
} elseif (-not $ok) {
  Say "not starting Xenia after a failed update"
}
if ($ok) { exit 0 } else { exit 1 }
