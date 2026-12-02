# swap the staged build into the install folder, only while Xenia isn't running (copies over, deletes nothing)
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; $s="$u\staged\Xenia"; $d = $env:XENIA_INSTALL; if (-not $d) { throw "set XENIA_INSTALL to the install folder" }
if (-not (Test-Path "$s\Xenia.exe")) { "NO STAGED BUILD"; exit 1 }
if (Get-Process Xenia, Xenia-Win64-Shipping -ErrorAction SilentlyContinue) { "SKIP: Xenia is running"; exit 3 }
robocopy $s $d /E /NFL /NDL /NJH /NJS /NP | Out-Null
"INSTALLED $d $(Get-Date -Format HH:mm)"
