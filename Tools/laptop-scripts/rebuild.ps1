param([string]$Zip)
$ErrorActionPreference = "Continue"
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; $p="$u\Xenia"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
if ($Zip) {
  Remove-Item "$u\_in" -Recurse -Force -ErrorAction SilentlyContinue
  Expand-Archive $Zip -DestinationPath "$u\_in" -Force
  Get-ChildItem "$u\_in" -File | % {
    if ($_.Extension -eq '.py') { $dst = "$p\Scripts\$($_.Name)" } else { $dst = "$p\Source\Xenia\$($_.Name)" }
    Copy-Item $_.FullName $dst -Force
    (Get-Item $dst).LastWriteTime = Get-Date   # zip keeps old mtimes; UBT would think it's up to date
  }
}
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' XeniaEditor Win64 Development "-Project=$p\Xenia.uproject" -WaitMutex 2>&1 | Select-String 'error|Result:' | % Line
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' "$p\Xenia.uproject" "-ExecutePythonScript=$p\Scripts\BuildSlice.py" -unattended -nullrhi -nosplash -stdout -FullStdOutLogOutput 2>&1 | Out-File "$u\build_slice.log"
Select-String "$u\build_slice.log" -Pattern 'XSLICE DONE|LogPython: Error' | Select -First 10 | % Line
