# Xenia automatic update. Xenia starts this when a newer release is on GitHub, then closes itself.
# It downloads the release zip, checks its SHA-256 against the release's .sha256 file, waits for Xenia to close,
# swaps the new build into this folder and starts Xenia again. Your progress isn't in this folder (it's on the
# server and in %LOCALAPPDATA%\Xenia), so nothing of yours is touched. Log: %LOCALAPPDATA%\Xenia\Saved\Logs\XeniaUpdate.log
param(
  [Parameter(Mandatory=$true)][string]$InstallDir,
  [Parameter(Mandatory=$true)][string]$ZipUrl,
  [Parameter(Mandatory=$true)][string]$ShaUrl,
  [string]$Tag = 'new',
  [int]$WaitPid = 0,
  [switch]$NoLaunch,
  [switch]$DevLocal   # testing only: allow local files instead of the official download links
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$logDir = Join-Path $env:LOCALAPPDATA 'Xenia\Saved\Logs'
New-Item -ItemType Directory -Force $logDir | Out-Null
$log = Join-Path $logDir 'XeniaUpdate.log'
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Add-Content -Path $log -Encoding UTF8 }
# Only the official Xenia releases are ever downloaded (GitHub serves the files from its own download host after a redirect).
$Official = 'https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/'
function Fetch($url, $out) {
  if ($url -match '^[A-Za-z]:\\' -or $url -match '^file:') {
    if (-not $DevLocal) { throw "refusing a local file outside test mode: $url" }
    Copy-Item ($url -replace '^file:///?', '') $out -Force; return
  }
  if (-not $url.StartsWith($Official, [System.StringComparison]::OrdinalIgnoreCase) -or $url -match '\.\.') { throw "refusing a download that isn't an official Xenia release: $url" }
  $curl = Join-Path $env:SystemRoot 'System32\curl.exe'
  if (Test-Path $curl) { & $curl -L --proto '=https' --proto-redir '=https' --max-redirs 5 --fail --silent --show-error --retry 3 -o $out $url; if ($LASTEXITCODE -ne 0) { throw "download failed ($LASTEXITCODE): $url" } }
  else { Invoke-WebRequest -UseBasicParsing -MaximumRedirection 5 -Uri $url -OutFile $out }
}

$InstallDir = $InstallDir.TrimEnd('\')
$work = Join-Path $env:TEMP "XeniaUpdate-$Tag-$PID"
$ok = $false
try {
  Say "update to $Tag into $InstallDir"
  if (-not (Test-Path (Join-Path $InstallDir 'Xenia.exe'))) { throw "no Xenia.exe in $InstallDir" }
  New-Item -ItemType Directory -Force $work | Out-Null
  $zip = Join-Path $work 'Xenia.zip'; $shaFile = Join-Path $work 'Xenia.zip.sha256'
  Fetch $ShaUrl $shaFile
  $want = ([regex]::Match((Get-Content $shaFile -Raw), '[0-9a-fA-F]{64}')).Value
  if (-not $want) { throw 'the .sha256 file has no checksum' }
  Fetch $ZipUrl $zip
  $got = (Get-FileHash -Algorithm SHA256 $zip).Hash
  if ($got -ine $want) { throw "checksum mismatch: got $got want $want" }
  Say "downloaded $([math]::Round((Get-Item $zip).Length / 1MB)) MB, checksum OK"
  $x = Join-Path $work 'x'; New-Item -ItemType Directory -Force $x | Out-Null
  $tar = Join-Path $env:SystemRoot 'System32\tar.exe'
  if (Test-Path $tar) { & $tar -xf $zip -C $x; if ($LASTEXITCODE -ne 0) { throw "unzip failed ($LASTEXITCODE)" } } else { Expand-Archive $zip -DestinationPath $x -Force }
  $exe = Get-ChildItem $x -Recurse -Depth 2 -Filter 'Xenia.exe' | Select-Object -First 1
  if (-not $exe) { throw 'the zip has no Xenia.exe' }
  $src = $exe.Directory.FullName
  # wait for the game to close (it closes itself right after starting this)
  if ($WaitPid -gt 0) { try { Wait-Process -Id $WaitPid -Timeout 90 -ErrorAction SilentlyContinue } catch {} }
  for ($i = 0; $i -lt 90 -and (Get-Process -Name 'Xenia-Win64-Shipping' -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($InstallDir, 'OrdinalIgnoreCase') }); $i++) { Start-Sleep 1 }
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
} finally {
  Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}
if (-not $NoLaunch) { Start-Process -FilePath (Join-Path $InstallDir 'Xenia.exe') -WorkingDirectory $InstallDir }
if ($ok) { exit 0 } else { exit 1 }
