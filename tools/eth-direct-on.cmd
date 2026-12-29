@echo off
rem Set the Ethernet adapter to 192.168.50.2/24 (no gateway) for a direct cable to the Pi.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0eth-direct.ps1" -Mode on
