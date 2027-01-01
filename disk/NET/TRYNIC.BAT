@echo off
if "%NETOK%"=="1" goto end
if "%1"=="M" goto loaded
A:\NET\NETDET %1 %TMP%\NIC.BAT
if not errorlevel 1 goto load
if "%1"=="1" echo No supported network card found.
goto end
:load
call %TMP%\NIC.BAT
:loaded
A:\NET\NETDET /c
if errorlevel 1 goto nodrv
A:\NET\DRVFIX
if "%CARD%"=="" set CARD=%1
A:\NET\DHCP -retries 3 -timeout 10
if errorlevel 1 goto nodhcp
set NETOK=1
goto end
:nodrv
echo The driver did not load.
goto end
:nodhcp
echo The card got no address from DHCP.
if "%1"=="M" goto end
A:\NET\TERMIN 0x60 >NUL
:end
