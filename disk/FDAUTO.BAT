@echo off
set PATH=A:\;A:\NET;A:\DOS
set TMP=R:
echo.
echo === PUPPET network floppy ===
echo.
rem RAM disk R: (8 or 2 MB); tested by writing, because R:\NUL always exists
A:\DOS\RDISK /S8 /:R >NUL
copy /Y A:\NET\MTCP.CFG R:\ >NUL
if exist R:\MTCP.CFG goto ram
A:\DOS\RDISK /S2 /:R >NUL
copy /Y A:\NET\MTCP.CFG R:\ >NUL
if exist R:\MTCP.CFG goto ram
set TMP=A:
:ram
set MTCPCFG=%TMP%\MTCP.CFG
call A:\NETUP.BAT
if exist A:\TEST.BAT call A:\TEST.BAT
