# Gotowe składniki dyskietki

Pliki binarne innych autorów, bez zmian. `tools/fetch.sh` odtwarza je z oryginalnych archiwów i sprawdza sumy SHA-256 (adresy i sumy są w skrypcie).

| Katalog | Co to jest | Źródło | Licencja |
|---|---|---|---|
| `dos/x86BOOT.img` | dyskietka startowa FreeDOS 1.4: jądro, FreeCOM i narzędzia | ibiblio, FreeDOS 1.4 Floppy Edition | GPL |
| `dos/HimemX.exe` | pamięć XMS | pakiet FreeDOS `himemx` | GPL, Artistic, częściowo domena publiczna |
| `dos/RDISK.COM` | RAM-dysk | pakiet FreeDOS `rdisk` | darmowy, ze źródłami |
| `drivers/` | packet drivery Crynwr i producentów kart | pakiet FreeDOS `crynwr` | Crynwr: GPL; sterowniki producentów (m.in. Realtek, AMD, DEC, National, Davicom): własne warunki |
| `drivers/3C509116.COM` | 3C509 w wersji 11.6 | crynwr.com | GPL |
| `drivers/E1000PKT.COM` | Intel PRO/1000 | pakiet FreeDOS `e1000pkt` | GPL 2 |
| `mtcp/` | mTCP 2026-12-23: DHCP, FTP, HTGET, PING | brutman.com | GPL 3 |

Pliki licencji i opisy z archiwów są w `doc/`. Na dyskietkę trafia tylko część tych plików, listę ma `tools/mkimage.py`.

**Przed opublikowaniem repozytorium** sprawdź sterowniki producentów: nie wszystkie mają jasną zgodę na rozpowszechnianie. Programy na GPL wymagają też wskazania źródeł.
