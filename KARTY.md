# Obsługa kart sieciowych

Stan na 2027-01-01. Wszystkie wyniki pochodzą z emulatorów (QEMU 11.2, 86Box 7.0-beta), **nie z prawdziwych kart**.

Test: start z gotowego obrazu `build/puppet.img` bez żadnych podpowiedzi, wykrycie karty, sterownik, DHCP, pobranie 150 KB przez HTTP i porównanie bajt po bajcie, a potem zdalne sterowanie: plik w obie strony, ekran i klawisz.

## Działa (wykrywane automatycznie)

| Karta | Szyna | Sterownik | Uwagi |
|---|---|---|---|
| 3Com 3C905, 3C905B, 3C900B | PCI | **C90XPKT** (własny) | także gdy BIOS nie włączył bus masteringu |
| 3Com 3C590, 3C595 | PCI | **C59XPKT** (własny) | bez DMA, więc działa też bez bus masteringu; sam wybiera złącze (TX, TP, BNC, AUI) |
| 3Com 3C592, 3C597 | EISA | **C59XPKT** (własny) | |
| Intel PRO/100: 82557, 82558, 82559, 82559ER, ICH | PCI | **E100P** (własny) | gotowe E100BPKT i E100PKT nie odbierają pakietów w emulatorach |
| Intel PRO/1000: 82540, 82543, 82544, 82545 (miedź) | PCI | **E1000P** (własny) | działa przez porty I/O albo pamięć powyżej 1 MB; czeka na łącze do 6 s |
| 3Com 3C515 | ISA PnP i zwykłe ISA | **C59XPKT** (własny) | bez DMA |
| Intel EtherExpress PRO/10 (82595) | ISA PnP i zwykłe ISA | EPROPKT | detektor sam czyta IRQ z EEPROM karty |
| Realtek RTL8139 | PCI | RTSPKT | |
| Realtek RTL8029 i inne NE2000 PCI | PCI | NE2000 | |
| AMD PCnet-PCI II, PCnet-FAST III | PCI | PCNTPK | |
| DEC Tulip 21040, 21140, 21143 | PCI | DC | |
| National DP83815 | PCI | C83815 | gubi serie małych ramek, potrzebne MTU 1500 |
| Realtek RTL8019AS, D-Link DE-220P | ISA PnP | NE2000 | detektor sam aktywuje kartę, gdy BIOS nie zna PnP |
| AMD PCnet-ISA+ | ISA PnP | PCNTPK | |
| 3Com 3C509B | ISA | 3C509 v11.6 | starsza wersja z pakietu FreeDOS nie działa |
| 3Com 3C503 | ISA | 3C503 | IRQ ustawia detektor; 86Box ma je na sztywno, test z `[irq=5]` |
| NE2000, NE1000 i klony | ISA | NE2000, NE1000 | I/O i IRQ mierzone, sprawdzone IRQ 3, 5, 9, 10 |
| SMC/WD 8003E, 8003EB, 8013EBT | ISA | SMC_WD | I/O, IRQ i adres pamięci dobiera detektor |
| AMD PCnet-ISA, Novell NE2100 | ISA | PCNTPK, potem NE2100 | IRQ i DMA mierzone |

## Wykrywane, ale nietestowane

Emulatory nie mają tych kart, sterownik jest na dyskietce:

- C59XPKT: 3C595-T4, 3C595-MII, złącze 100FX
- 3C509: 3C579 (EISA)
- C90XPKT: 3C900, 3C905C, 3C920, 3C980, 3CSOHO100-TX
- DM9PCIPD: Davicom DM9102
- EXP16: Intel EtherExpress 16 (ISA)
- E1000P: układy 82541, 82546, 82547, 82545GM, 82546GB
- E1000PKT (Intel): PRO/1000 światłowodowe 82544 i 82545; poza tym zapas, gdy E1000P nie ruszy

## Rozpoznawane bez sterownika (kolejka)

1. VIA Rhine: VT86C100A, VT6102, VT6105 (D-Link DFE-530TX)
2. SMC EtherPower II 9432 (EPIC/100)
3. SiS 900
4. Intel PRO/1000 światłowodowe 82542, 82543 i 82546
5. SMC Ultra/EtherEZ, TI ThunderLAN, klony Tulip (Lite-On PNIC, Macronix, ADMtek), Sundance ST201, Winbond W89C840

Jeszcze nierozpoznawane: Intel EtherExpress 10 ISA (wcześniejsza odmiana 82595 z innym układem EEPROM), EISA inne niż 3Com, SMC 91C9x, Crystal CS89x0, MCA, PCMCIA.

## Znane braki własnych sterowników

- Zmiana łącza po starcie (np. przełożenie kabla) wymaga ponownego załadowania.
- E100P: brak obejścia błędu wczesnych 82557, które przy 10 Mb/s mogą przestać odbierać.
- C59XPKT: złącze jest wybierane raz, przy ładowaniu. Po przełożeniu kabla do innego gniazda wpisz `SIEC`.
- C90XPKT i E100P: brak trybu bez DMA. Dla 3C90x do sprawdzenia w dokumentacji, Intel PRO/100 go nie ma.
- E1000P: PRO/1000 działa tylko przez DMA, więc wymaga bus masteringu. Karta bez portów I/O (82543) wymaga trybu rzeczywistego, czyli bez EMM386.
- E1000P: 82541 i 82547 nie mają osobnej procedury przygotowania PHY, więc mogą nie nawiązać łącza.
- PRO/10 z IRQ 2 wymaga, żeby BIOS przekazywał przerwanie 9 jako 2. Tak robi zwykły BIOS AT, ale nie BIOS w QEMU. Gdy EEPROM nie ma wpisanego IRQ, karta jest pokazywana jako „brak sterownika”.
- SMC/WD 8013EBT: gdy pamięć karty jest na sztywno pod innym adresem niż D000h, sterownik się nie ładuje (w 86Box przy `ram_addr=D8000`).
- 3C515 pod adresem 3E0h koliduje z kontrolerem dyskietek. Trzeba ją przestawić programem 3Com.

## Uruchamianie testów

```
make
python3 tests/disk.py qemu:rtl8139 box:3c905b 'box:ne2k[irq=5,base=0320]'   # gotowa dyskietka na wybranych kartach
python3 tests/edge.py                                                       # brak karty, dwie karty, mało RAM, FTP, stały adres
python3 tests/remote.py                                                     # zdalne sterowanie, także z gubieniem pakietów i w trakcie FTP
python3 tests/nic.py nazwa box:3c905b 'C90XPKT 0x60' build/C90XPKT.COM      # sam sterownik
python3 tests/dbg.py box:ne2k 'NETDET 1 X.BAT;call X.BAT;DHCP'              # własne polecenia i zapis ekranu
```

Części kart nie ma w żadnym emulatorze. `tests/qemu/build.sh` kompiluje w `.cache` osobne QEMU, które je dodaje:

- 3C590, 3C595, 3C592, 3C597, 3C515: model układu 3Com z 86Box. Opcja `media=` (np. `qemu:3c590,media=bnc`) mówi, do którego złącza wpięto kabel. Model przerywa test, gdy sterownik użyje DMA.
- `epro10`, `epro10p`: **własny** model Intel 82595, napisany według sterowników z Linuksa i Crynwr. EPROPKT też pochodzi z Crynwr, więc ten test słabiej niż inne potwierdza działanie na prawdziwej karcie.
- `e1000-82543gc` i działające porty I/O w kartach `+e1000...`: nasza łatka na model z QEMU.

Testy same wybierają to QEMU po nazwie karty. Znak `+` przed nazwą wymusza je dla pozostałych.

Zmienne: `V=1` (pełny zapis), `LIMIT` (sekundy), `WORKERS`, `REALTIME=1` (86Box bez przyspieszenia), dla `nic.py` także `MTU` i `ROUNDS`.
