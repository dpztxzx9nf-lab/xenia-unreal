@echo off
rem Xenia v0.3 - lets the second player connect when you HOST. Only the host needs this (once).
rem Windows will ask "Do you want to allow this app to make changes?" - click Yes.
net session >nul 2>&1
if %errorlevel% neq 0 (
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)
set "EXE=%~dp0Xenia\Binaries\Win64\Xenia-Win64-Shipping.exe"
netsh advfirewall firewall delete rule name="Xenia game" >nul 2>&1
netsh advfirewall firewall add rule name="Xenia game" dir=in action=allow program="%EXE%" enable=yes profile=any >nul
netsh advfirewall firewall add rule name="Xenia game" dir=in action=allow protocol=UDP localport=7777 enable=yes profile=any >nul
echo.
echo Done. Xenia is allowed through the Windows firewall.
echo You can close this window.
pause >nul
