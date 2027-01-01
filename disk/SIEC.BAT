@echo off
rem Wykrywa karte, laduje sterownik i pobiera adres z DHCP.
rem Gdy karta nie dostanie adresu, probuje nastepnej.
rem Gdy zadna nie dostanie, pierwsza dziala ze stalym adresem z ADRES.BAT.
set NETOK=
set KARTA=
A:\NET\PUPPET /u >NUL
A:\NET\NETDET /c
if not errorlevel 1 A:\NET\TERMIN 0x60 >NUL
copy /Y A:\NET\MTCP.CFG %MTCPCFG% >NUL
call A:\NET\TRYNIC.BAT 1
call A:\NET\TRYNIC.BAT 2
call A:\NET\TRYNIC.BAT 3
call A:\NET\TRYNIC.BAT 4
if "%NETOK%"=="1" goto ok
if "%KARTA%"=="" goto brak
echo.
echo DHCP nie odpowiada, ustawiam staly adres z pliku A:\ADRES.BAT.
call A:\ADRES.BAT
call A:\STATIC.BAT %ADRES% %MASKA% %BRAMA% %DNS%
if "%NETOK%"=="2" goto info
:brak
echo.
echo Brak sieci. Wpisz SIEC, aby sprobowac ponownie.
goto end
:ok
echo.
echo Siec dziala: %NIC%
A:\NET\PUPPET
:info
echo.
echo   FTP serwer              pobieranie i wysylanie plikow
echo   HTGET -o plik http://.. pobranie pliku przez HTTP
echo   PING adres              test polaczenia
echo   SIEC                    ponowne wykrycie karty i DHCP
echo.
echo Pliki zapisuj na %TMP% (RAM) albo C: (dysk FAT).
:end
