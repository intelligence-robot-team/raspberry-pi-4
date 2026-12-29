@echo off
rem Restore automatic IP (DHCP) on the Ethernet adapter.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0eth-direct.ps1" -Mode off
