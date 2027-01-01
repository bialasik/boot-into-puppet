; nicdb.inc - baza kart. Kody w szablonach: 1=IRQ, 2=I/O, 3=segment pamieci, 4=adres PCI, 5=DMA, 6=gniazdo EISA
t_c90x  db 'C90XPKT 0x60 /d:',4,0
t_c59x  db 'C59XPKT 0x60 /d:',4,0
t_c59e  db 'C59XPKT 0x60 /s:',6,0
t_e100  db 'E100P 0x60 /d:',4,0
t_e1000 db 'E1000P 0x60 /d:',4,0
t_e1int db 'E1000PKT 0x60',0
t_epro  db 'EPROPKT 0x60 ',1,' 0x',2,0
t_3c515 db 'C59XPKT 0x60 /i:',2,' /q:',1,0
t_rtl   db 'RTSPKT 0x60',0
t_pcnet db 'PCNTPK int=0x60',0
t_pcisa db 'PCNTPK int=0x60 irq=',1,' ioaddr=0x',2,' dma=',5,' bustype=isa',0
t_pcpnp db 'PCNTPK int=0x60 bustype=pnp',0
t_ne2100 db 'NE2100 0x60 ',1,' 0x',2,' ',5,0
t_dc    db 'DC 0x60',0
t_dp    db 'C83815 0x60',0
t_dm    db 'DM9PCIPD 0x60',0
t_ne2   db 'NE2000 0x60 ',1,' 0x',2,0
t_ne1   db 'NE1000 0x60 ',1,' 0x',2,0
t_wd    db 'SMC_WD 0x60 ',1,' 0x',2,' 0x',3,0
t_3c509 db '3C509 0x60',0
t_3c503 db '3C503 0x60 ',1,' 0x',2,0
t_exp16 db 'EXP16 0x60',0

%macro PCI 4                            ; producent, urzadzenie, szablon (0 = brak sterownika), nazwa
        dw %1,%2,%3,%4
%endmacro
pcitab:
%assign V 10B7h
        PCI V,9000h,t_c90x,n_c900
        PCI V,9001h,t_c90x,n_c900
        PCI V,9004h,t_c90x,n_c900b
        PCI V,9005h,t_c90x,n_c900b
        PCI V,9006h,t_c90x,n_c900b
        PCI V,900Ah,t_c90x,n_c900b
        PCI V,9050h,t_c90x,n_c905
        PCI V,9051h,t_c90x,n_c905
        PCI V,9055h,t_c90x,n_c905b
        PCI V,9056h,t_c90x,n_c905b
        PCI V,9058h,t_c90x,n_c905b
        PCI V,905Ah,t_c90x,n_c905b
        PCI V,9200h,t_c90x,n_c905c
        PCI V,9201h,t_c90x,n_c920
        PCI V,9202h,t_c90x,n_c920
        PCI V,9210h,t_c90x,n_c920
        PCI V,7646h,t_c90x,n_soho
        PCI V,9800h,t_c90x,n_c980
        PCI V,9805h,t_c90x,n_c980
        PCI V,5900h,t_c59x,n_c590
        PCI V,5950h,t_c59x,n_c595
        PCI V,5951h,t_c59x,n_c595
        PCI V,5952h,t_c59x,n_c595
%assign V 8086h
        PCI V,1229h,t_e100,n_p100
        PCI V,1209h,t_e100,n_p100
        PCI V,1029h,t_e100,n_p100
        PCI V,1030h,t_e100,n_p100
%assign D 1031h
%rep 4
        PCI V,D,t_e100,n_pich
%assign D D+1
%endrep
%assign D 1038h
%rep 7
        PCI V,D,t_e100,n_pich
%assign D D+1
%endrep
        PCI V,2449h,t_e100,n_pich
        PCI V,2459h,t_e100,n_pich
        PCI V,245Dh,t_e100,n_pich
        PCI V,1004h,t_e1000,n_p1000
        PCI V,1008h,t_e1000,n_p1000
        PCI V,100Ch,t_e1000,n_p1000
        PCI V,100Dh,t_e1000,n_p1000
        PCI V,100Eh,t_e1000,n_p1000
        PCI V,100Fh,t_e1000,n_p1000
        PCI V,1010h,t_e1000,n_p1000
        PCI V,1013h,t_e1000,n_p1000
        PCI V,1014h,t_e1000,n_p1000
%assign D 1015h
%rep 6
        PCI V,D,t_e1000,n_p1000
%assign D D+1
%endrep
        PCI V,101Dh,t_e1000,n_p1000
        PCI V,101Eh,t_e1000,n_p1000
        PCI V,1026h,t_e1000,n_p1000
%assign D 1075h
%rep 5
        PCI V,D,t_e1000,n_p1000
%assign D D+1
%endrep
        PCI V,107Ch,t_e1000,n_p1000
        PCI V,1009h,t_e1int,n_p1000f        ; swiatlowod: tylko sterownik Intela
        PCI V,1011h,t_e1int,n_p1000f
        PCI V,1000h,0,n_p1000f
        PCI V,1001h,0,n_p1000f
        PCI V,1012h,0,n_p1000f
        PCI 10ECh,8139h,t_rtl,n_8139
        PCI 10ECh,8138h,t_rtl,n_8139
        PCI 10ECh,8129h,t_rtl,n_8139
        PCI 1113h,1211h,t_rtl,n_8139
        PCI 1186h,1300h,t_rtl,n_8139
        PCI 1500h,1360h,t_rtl,n_8139
        PCI 4033h,1360h,t_rtl,n_8139
        PCI 126Ch,1211h,t_rtl,n_8139
        PCI 1259h,0A117h,t_rtl,n_8139
        PCI 10ECh,8029h,t_ne2,n_8029
        PCI 1050h,0940h,t_ne2,n_nepci
        PCI 1050h,5A5Ah,t_ne2,n_nepci
        PCI 11F6h,1401h,t_ne2,n_nepci
        PCI 8E2Eh,3000h,t_ne2,n_nepci
        PCI 4A14h,5000h,t_ne2,n_nepci
        PCI 12C3h,0058h,t_ne2,n_nepci
        PCI 12C3h,5598h,t_ne2,n_nepci
        PCI 1106h,0926h,t_ne2,n_nepci
        PCI 10BDh,0E34h,t_ne2,n_nepci
        PCI 1022h,2000h,t_pcnet,n_pcnet
        PCI 1022h,2001h,t_pcnet,n_pcnet
        PCI 1011h,0002h,t_dc,n_tulip
        PCI 1011h,0014h,t_dc,n_tulip
        PCI 1011h,0009h,t_dc,n_tulip
        PCI 1011h,0019h,t_dc,n_tulip
        PCI 100Bh,0020h,t_dp,n_dp
        PCI 1282h,9102h,t_dm,n_dm
        PCI 1282h,9100h,t_dm,n_dm
        PCI 1282h,9009h,t_dm,n_dm
        PCI 1106h,3043h,0,n_rhine
        PCI 1106h,3053h,0,n_rhine
        PCI 1106h,3065h,0,n_rhine
        PCI 1106h,3106h,0,n_rhine
        PCI 10B8h,0005h,0,n_epic
        PCI 10B8h,0006h,0,n_epic
        PCI 1039h,0900h,0,n_sis
        PCI 1039h,7016h,0,n_sis
        PCI 11ADh,0002h,0,n_pnic
        PCI 11ADh,0C115h,0,n_pnic
        PCI 10D9h,0512h,0,n_mx
        PCI 10D9h,0531h,0,n_mx
        PCI 1317h,0981h,0,n_admtek
        PCI 1317h,0985h,0,n_admtek
        PCI 104Ch,0500h,0,n_tlan
        PCI 0E11h,0AE32h,0,n_tlan
        PCI 0E11h,0AE34h,0,n_tlan
        PCI 0E11h,0AE35h,0,n_tlan
        PCI 13F0h,0201h,0,n_sund
        PCI 1186h,1002h,0,n_sund
        PCI 1050h,0840h,0,n_w840
        dw 0
eisatab:                                ; producent, produkt (bajty jak w portach nC80h), szablon, nazwa
        dw 6D50h,2059h,t_c59e,n_c592
        dw 6D50h,7059h,t_c59e,n_c597
        dw 6D50h,9050h,t_3c509,n_3c579
        dw 0
pnptab:                                 ; 4 bajty skompresowanego ID, szablon, nazwa
        db 41h,0D0h,80h,0D6h            ; PNP80D6 (zgodna z NE2000)
        dw t_ne2,n_nepnp
        db 4Ah,8Ch,80h,19h              ; RTL8019
        dw t_ne2,n_8019
        db 11h,8Bh,22h,01h              ; DLK2201 (DE-220P)
        dw t_ne2,n_de220
        db 04h,96h,55h,0AAh             ; ADV55AA (PCnet-ISA+)
        dw t_pcpnp,n_pcisa
        db 4Dh,0A3h,84h,16h             ; SMC8416 (EtherEZ)
        dw 0,n_ultra
        db 25h,0D4h,10h,30h             ; INT1030 (PRO/10+)
        dw t_epro,n_pro10
        db 50h,6Dh,50h,51h              ; TCM5051 (3C515)
        dw t_3c515,n_c515
        dd 0
n_c900  db '3Com 3C900',0
n_c900b db '3Com 3C900B',0
n_c905  db '3Com 3C905',0
n_c905b db '3Com 3C905B',0
n_c905c db '3Com 3C905C',0
n_c920  db '3Com 3C920',0
n_c980  db '3Com 3C980',0
n_soho  db '3Com 3CSOHO100-TX',0
n_c590  db '3Com 3C590',0
n_c595  db '3Com 3C595',0
n_c592  db '3Com 3C592 (EISA)',0
n_c597  db '3Com 3C597 (EISA)',0
n_p100  db 'Intel PRO/100',0
n_pich  db 'Intel PRO/100 VE/VM',0
n_p1000 db 'Intel PRO/1000',0
n_p1000f db 'Intel PRO/1000 (swiatlowod)',0
n_c515  db '3Com 3C515 (ISA)',0
n_8139  db 'Realtek RTL8139',0
n_8029  db 'Realtek RTL8029',0
n_8019  db 'Realtek RTL8019 (ISA PnP)',0
n_nepci db 'NE2000 PCI',0
n_nepnp db 'NE2000 (ISA PnP)',0
n_de220 db 'D-Link DE-220P',0
n_ne2   db 'NE2000 (ISA)',0
n_ne1   db 'NE1000 (ISA)',0
n_pcnet db 'AMD PCnet',0
n_pcisa db 'AMD PCnet-ISA',0
n_lance db 'AMD LANCE / NE2100',0
n_tulip db 'DEC 2104x/2114x Tulip',0
n_dp    db 'National DP83815',0
n_dm    db 'Davicom DM9102',0
n_wd    db 'SMC/WD 80x3',0
n_ultra db 'SMC Ultra/EtherEZ',0
n_3c509 db '3Com 3C509 EtherLink III',0
n_3c579 db '3Com 3C579 (EISA)',0
n_3c503 db '3Com 3C503 EtherLink II',0
n_exp16 db 'Intel EtherExpress 16',0
n_pro10 db 'Intel EtherExpress PRO/10 (ISA)',0
n_rhine db 'VIA Rhine',0
n_epic  db 'SMC EtherPower II (EPIC)',0
n_sis   db 'SiS 900',0
n_pnic  db 'Lite-On PNIC',0
n_mx    db 'Macronix MX987x5',0
n_admtek db 'ADMtek Comet',0
n_tlan  db 'TI ThunderLAN',0
n_sund  db 'Sundance ST201',0
n_w840  db 'Winbond W89C840',0
