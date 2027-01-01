@echo off
if "%2"=="" goto help
A:\NET\NETDET /c
if not errorlevel 1 goto cfg
if "%KARTA%"=="" set KARTA=1
A:\NET\NETDET %KARTA% %TMP%\NIC.BAT
if errorlevel 1 goto nocard
call %TMP%\NIC.BAT
A:\NET\NETDET /c
if errorlevel 1 goto nodrv
:cfg
copy /Y A:\NET\MTCP.CFG %MTCPCFG% >NUL
echo IPADDR %1>>%MTCPCFG%
echo NETMASK %2>>%MTCPCFG%
if not "%3"=="" echo GATEWAY %3>>%MTCPCFG%
if not "%4"=="" echo NAMESERVER %4>>%MTCPCFG%
set NETOK=2
echo.
echo Staly adres: %1 maska %2 (%NIC%)
A:\NET\PUPPET
goto end
:nocard
echo Nie znaleziono karty sieciowej.
goto end
:nodrv
echo Sterownik sie nie zaladowal.
goto end
:help
echo Uzycie:   STATIC adres maska [brama] [dns]
echo Przyklad: STATIC 192.168.1.50 255.255.255.0 192.168.1.1 192.168.1.1
:end
