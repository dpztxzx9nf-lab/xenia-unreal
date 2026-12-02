# swap the staged build into C:\Projects\Xenia, only while Xenia isn't running (copies over, deletes nothing)
$u='C:\Users\Golf\engine-test\unreal'; $s="$u\staged\Xenia"; $d='C:\Projects\Xenia'
if (-not (Test-Path "$s\Xenia.exe")) { "NO STAGED BUILD"; exit 1 }
if (Get-Process Xenia, Xenia-Win64-Shipping -ErrorAction SilentlyContinue) { "SKIP: Xenia is running"; exit 3 }
robocopy $s $d /E /NFL /NDL /NJH /NJS /NP | Out-Null
"INSTALLED $d $(Get-Date -Format HH:mm)"
