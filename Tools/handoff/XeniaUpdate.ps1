# Xenia automatic update. Xenia starts this script itself; nobody runs it by hand.
#   -Mode Prefetch  (v0.8.1+) while you play: download the new release, check its SHA-256 against the release's
#                   .sha256 file and unpack it next to your saves. Nothing in the game folder is touched.
#   -Mode Apply     (v0.8.1+) when the server goes down for the update (or Xenia is on its menu): wait for Xenia to
#                   close, swap the prefetched build into this folder and start Xenia again (it joins the server by itself).
#   -Mode All       (default; what v0.7/v0.8 do) download + check + swap + start Xenia, in one go.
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
$safeTag = ($Tag -replace '[^0-9A-Za-z.\-]', '_')
$updRoot = Join-Path $SavedDir 'Update'
$stage = Join-Path $updRoot "stage-$safeTag"      # holds x\ (the unpacked release) and ready.ok once it is downloaded and verified
$ok = $false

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
  # wait for the game to close (it closes itself right after starting this)
  if ($WaitPid -gt 0) { try { Wait-Process -Id $WaitPid -Timeout 90 -ErrorAction SilentlyContinue } catch {} }
  for ($i = 0; $i -lt 90 -and (Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Id -ne $PID -and $_.Path -and $_.Path.StartsWith($InstallDir + '\', 'OrdinalIgnoreCase') }); $i++) { Start-Sleep 1 }
  # swap: the game's own folders are mirrored (old files go), top-level files are replaced; nothing else here is deleted
  foreach ($d in 'Engine', 'Xenia') {
    if (Test-Path (Join-Path $src $d)) {
      robocopy (Join-Path $src $d) (Join-Path $InstallDir $d) /MIR /XD Saved /R:10 /W:2 /NFL /NDL /NJH /NJS /NP | Out-Null
      if ($LASTEXITCODE -ge 8) { throw "copy failed for $d (robocopy $LASTEXITCODE)" }
    }
  }
  robocopy $src $InstallDir /LEV:1 /R:10 /W:2 /NFL /NDL /NJH /NJS /NP | Out-Null
  if ($LASTEXITCODE -ge 8) { throw "copy failed (robocopy $LASTEXITCODE)" }
  Say "installed $Tag"
  $ok = $true
} catch {
  Say "FAILED: $($_.Exception.Message)"
  if ($Mode -eq 'Prefetch') { exit 1 }
} finally {
  if ($Mode -ne 'Prefetch' -and $ok) { Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue }
}
# start Xenia again whatever happened (a failed update must never leave a player without the game); it rejoins the server by itself
if (-not $NoLaunch) {
  $launchArgs = ''
  if ($ArgsFile -and (Test-Path $ArgsFile)) { $launchArgs = (Get-Content $ArgsFile -Raw).Trim() }
  Say "starting Xenia $launchArgs"
  if ($launchArgs) { Start-Process -FilePath (Join-Path $InstallDir 'Xenia.exe') -WorkingDirectory $InstallDir -ArgumentList $launchArgs }
  else { Start-Process -FilePath (Join-Path $InstallDir 'Xenia.exe') -WorkingDirectory $InstallDir }
}
if ($ok) { exit 0 } else { exit 1 }
