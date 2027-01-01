# PUPPET: dyskietka sieciowa dla starych PC

[English version](README.md)

Dyskietka 1,44 MB z FreeDOS, która sama wykrywa kartę sieciową (PCI, EISA, ISA PnP i starsze ISA), ładuje sterownik i łączy się z siecią. Potem można pobierać pliki przez FTP, a Claude może obsługiwać ten komputer zdalnie. Wymaga procesora 386 lub nowszego.

## Nagranie dyskietki na Macu

Gotowy obraz to `build/puppet.img`. Można też pobrać `boot-into-puppet.img` z [wydania na GitHubie](../../releases/latest). Nie ma w nim klucza, więc żeby działało zdalne sterowanie, najpierw go wpisz: `python3 remote/puppet.py klucz boot-into-puppet.img`.

1. Włóż dyskietkę do stacji USB i znajdź jej numer: `diskutil list` (dysk o rozmiarze 1.5 MB).
2. Odmontuj ją: `diskutil unmountDisk /dev/diskN`
3. Nagraj: `sudo dd if=build/puppet.img of=/dev/rdiskN bs=18k`

`dd` kasuje cały wskazany dysk, więc sprawdź numer dwa razy. W emulatorze stacji (Gotek) wystarczy skopiować plik obrazu na pendrive.

## Co się dzieje po starcie

1. Detektor szuka kart: najpierw PCI, potem EISA i ISA PnP, na końcu starsze karty ISA.
2. Ładuje sterownik i prosi o adres z DHCP. Gdy karta go nie dostanie, próbuje następnej.
3. Gdy żadna nie dostanie adresu, pierwsza działająca karta dostaje stały adres z pliku `ADRES.BAT`, domyślnie 169.254.1.200.
4. Włącza się zdalne sterowanie. Na ekranie jest adres, pod którym działa.

`ADRES.BAT` można zmienić na dyskietce albo w katalogu `disk/` i zbudować obraz ponownie. Domyślny adres pasuje do kabla wpiętego wprost w Maca lub Windows. W sieci z routerem bez DHCP wpisz wolny adres z tej sieci.

## Polecenia

| Polecenie | Działanie |
|---|---|
| `FTP serwer` | pobieranie i wysyłanie plików |
| `HTGET -o plik http://...` | pobranie pliku przez HTTP |
| `PING adres` | test połączenia |
| `SIEC` | ponowne wykrycie karty i DHCP |
| `STATIC adres maska [brama] [dns]` | ręczne ustawienie adresu |
| `PUPPET`, `PUPPET /u` | włączenie i wyłączenie zdalnego sterowania |
| `NETDET 1 plik.bat` | sam detektor, bez ładowania sterownika |

Pliki najlepiej zapisywać na `R:` (RAM-dysk 8 albo 2 MB) lub na `C:` z partycją FAT. Przy mniej niż około 4 MB pamięci RAM-dysku nie ma i robocze pliki trafiają na `A:`.

Obsługiwane karty i wyniki testów: [KARTY.md](KARTY.md).

## Zdalne sterowanie przez Claude

Serwer MCP jest w tym katalogu (`.mcp.json`), więc wystarczy otworzyć go w Claude Code. Przy pierwszym razie Claude Code zapyta o zgodę na serwer `puppet`. Potem można pisać zwykłym językiem, np. „sprawdź, co jest na dysku C: starego komputera”.

Claude widzi ekran (także graficzny), wpisuje klawisze, uruchamia polecenia i dostaje ich wynik, kopiuje pliki w obie strony i restartuje komputer. Działa to równolegle z FTP.

To samo z terminala:

```
python3 remote/puppet.py szukaj                     # kto odpowiada w sieci
python3 remote/puppet.py ekran
python3 remote/puppet.py run "dir c:\"
python3 remote/puppet.py --host 192.168.1.50 info   # z podanym adresem
```

- **Szukanie:** komputer w tej samej sieci znajduje się sam. W innej podsieci podaj adres: `--host`, zmienna `PUPPET_HOST` albo po prostu powiedz go Claude.
- **Klucz:** `make` tworzy `klucz.txt` i wpisuje go na dyskietkę. Bez niego nikt nie wyda poleceń. Po zmianie klucza nagraj dyskietkę ponownie.
- **Brak szyfrowania:** ruch da się podsłuchać, więc używaj tego tylko w zaufanej sieci lokalnej.
- **Adres z DHCP nie jest odnawiany.** Gdy komputer działa dłużej niż dzierżawa adresu (zwykle doba), wpisz `SIEC`.
- **Kiedy nie pomoże:** program, który zawiesił się z wyłączonymi przerwaniami, wymaga przycisku reset. Nie jest sprawdzone działanie pod Windows ani w grach w trybie chronionym.

Opis techniczny: [remote/PROTOKOL.md](remote/PROTOKOL.md).

## Budowanie

GitHub sam buduje obraz po każdym pushu i uruchamia go w QEMU. Wypchnięcie tagu, np. `v0.1.0`, tworzy wydanie. Na własnym komputerze:

Potrzebne: `nasm`, `mtools`, Python 3.

```
make              # build/puppet.img
```

Gotowe składniki (FreeDOS, mTCP, sterowniki) są w [vendor/](vendor/README.md) razem z opisem pochodzenia i licencji. Własne sterowniki i detektor są w `src/pkt`, agent zdalnego sterowania w `src/remote`, jego obsługa na Macu w `remote`, pliki wsadowe dyskietki w `disk`.

Testy potrzebują emulatorów, które trafiają do `.cache` poza repozytorium: `tests/fetch86box.sh` pobiera 86Box, a `tests/qemu/build.sh` kompiluje QEMU z brakującymi kartami.
