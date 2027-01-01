@echo off
if "%NETOK%"=="1" goto end
A:\NET\NETDET %1 %TMP%\NIC.BAT
if not errorlevel 1 goto load
if "%1"=="1" echo Nie znaleziono obslugiwanej karty sieciowej.
goto end
:load
call %TMP%\NIC.BAT
A:\NET\NETDET /c
if errorlevel 1 goto nodrv
if "%KARTA%"=="" set KARTA=%1
A:\NET\DHCP -retries 3 -timeout 10
if errorlevel 1 goto nodhcp
set NETOK=1
goto end
:nodrv
echo Sterownik sie nie zaladowal.
goto end
:nodhcp
echo Karta nie dostala adresu z DHCP.
A:\NET\TERMIN 0x60 >NUL
:end
