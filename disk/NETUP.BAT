@echo off
rem Detects the card, loads its driver and gets an address from DHCP.
rem If the card gets no address, the next one is tried.
rem If none does, the first one runs with the fixed address from ADDRESS.BAT.
rem NETUP driver parameters   loads that driver instead, see A:\NET\MANUAL.TXT
set NETOK=
set CARD=
A:\NET\PUPPET /u >NUL
A:\NET\NETDET /c
if not errorlevel 1 A:\NET\TERMIN 0x60 >NUL
copy /Y A:\NET\MTCP.CFG %MTCPCFG% >NUL
if not "%1"=="" goto manual
call A:\NET\TRYNIC.BAT 1
call A:\NET\TRYNIC.BAT 2
call A:\NET\TRYNIC.BAT 3
call A:\NET\TRYNIC.BAT 4
goto loaded
:manual
set NIC=%1
A:\NET\%1 %2 %3 %4 %5 %6 %7 %8 %9
call A:\NET\TRYNIC.BAT M
:loaded
if "%NETOK%"=="1" goto ok
if "%CARD%"=="" goto nonet
echo.
echo DHCP does not answer, using the fixed address from A:\ADDRESS.BAT.
call A:\ADDRESS.BAT
call A:\STATIC.BAT %ADDR% %MASK% %GATEWAY% %DNS%
if "%NETOK%"=="2" goto info
:nonet
echo.
echo No network. Type NETUP to try again.
echo Old or unusual card: see A:\NET\MANUAL.TXT
goto end
:ok
echo.
echo Network is up: %NIC%
A:\NET\PUPPET
:info
echo.
echo   FTP server              transfer files
echo   HTGET -o file http://.. download a file over HTTP
echo   PING address            test the connection
echo   NETUP                   detect the card and run DHCP again
echo.
echo Save files to %TMP% (RAM) or C: (FAT disk).
:end
