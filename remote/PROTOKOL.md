# Protokół zdalnego sterowania

Agent `PUPPET.COM` ([src/remote/puppet.asm](../src/remote/puppet.asm)) słucha na porcie UDP 19930 pod tym samym adresem IP co programy mTCP. Klientem jest [puppet.py](puppet.py), a [mcp_server.py](mcp_server.py) udostępnia go Claude.

## Jak agent współdzieli kartę

Agent rejestruje się u packet drivera jako odbiorca IP i ARP, po czym przejmuje INT 60h i sam udaje packet driver. Pakiety na swój port zatrzymuje, resztę oddaje programowi, który się u niego zarejestrował. Sam odpowiada na ARP, więc komputer jest widoczny także wtedy, gdy nie działa żaden program sieciowy.

Operacje są dwojakie:

- **szybkie** (ekran, klawisze, pamięć, porty, restart) wykonują się od razu po odebraniu pakietu, gdy sterownik karty skończył pracę. Działają także przy zawieszonym programie, o ile przerwania są włączone.
- **INTR** (DOS i BIOS) czekają na bezpieczną chwilę: InDOS = 0 albo INT 28h, brak błędu krytycznego, brak operacji dyskowej i innego przerwania sprzętowego w toku.

## Pakiet

Liczby są little-endian.

| Offset | Pole | Opis |
|---|---|---|
| 0 | `PUP1` | znacznik |
| 4 | podpis, 8 bajtów | początek Chaskey-12 z bajtów od 12 do końca |
| 12 | sesja, 4 | losowa od załadowania agenta; w HELLO zero |
| 16 | numer, 4 | rośnie z każdą operacją |
| 20 | operacja, 1 | w odpowiedzi z ustawionym bitem 7 |
| 21 | status, 1 | 0 dobrze, 1 w toku, 2 zajęty inną operacją, 3 odrzucone, 4 nieznana sesja |
| 22 | długość danych, 2 | |
| 24 | dane | najwyżej 1126 bajtów |

Pakiet ze złym podpisem agent pomija bez odpowiedzi. Numer mniejszy od ostatniego też pomija, a taki sam uznaje za powtórkę zgubionej odpowiedzi: nie wykonuje operacji drugi raz, tylko wysyła wynik ponownie.

| Nr | Operacja | Dane |
|---|---|---|
| 0 | HELLO | 8 losowych bajtów, wracają w odpowiedzi razem z opisem agenta; może być rozgłoszeniem |
| 1 | PEEK | segment, offset, długość, krok (1), płaszczyzna VGA (1, FFh = brak) |
| 2 | POKE | segment, offset, bajty |
| 3 | PORT | rozmiar 1/2/4 (+80h zapis), port, wartość (4) |
| 4 | KEYS | słowa do bufora klawiatury BIOS; wynik: ile się zmieściło |
| 5 | SCAN | surowe kody przez kontroler klawiatury |
| 6 | STAT | licznik INT 28h, zegar, InDOS, błąd krytyczny, INT 13h, stan INTR, bieżący PSP |
| 7 | INDEX | port indeksu, pierwszy rejestr, ile (rejestry VGA) |
| 8 | BOOT | 0 szybki restart, 1 pełny |
| 9 | CANCEL | rezygnacja z czekającego INTR |
| 10 | INTR | numer przerwania, 0, skąd wynik (segment, offset, długość), rejestry AX BX CX DX SI DI BP DS ES, dane |

Segment FFFFh oznacza segment agenta. INTR odrzuca funkcje DOS-u 00–0Ch, 31h, 4Bh i 4Ch, bo wywołane z agenta uszkodziłyby działający program.

## Zabezpieczenie

Klucz ma 128 bitów i leży w `klucz.txt` oraz na dyskietce w `NET\KLUCZ.TXT`. Podpis chroni przed obcymi poleceniami i ich powtarzaniem, ale **treść nie jest szyfrowana**: kto podsłuchuje sieć, zobaczy ekran i wpisywany tekst. Używaj tego tylko w zaufanej sieci lokalnej i nie wystawiaj portu do internetu.
