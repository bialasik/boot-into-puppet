/*
 * Less common ISA and EISA network cards for QEMU, only for testing detection and the prebuilt packet drivers.
 * Registers as described by the Linux drivers and the Crynwr sources. One small model per chip family:
 *   8390:    hppclan, hpplus, ethiie, smcultra (ISA), lne390, es3210 (EISA)
 *   82586:   ni5210, attlan, 3c507          MB86965: at1700, dk86965
 *   LANCE:   ni6510 (QEMU's pcnet core)     SEEQ:    ni5010
 *   3c505: the command interface of its firmware
 */
#include "qemu/osdep.h"
#include "qemu/error-report.h"
#include "qemu/timer.h"
#include "qemu/module.h"
#include "hw/isa/isa.h"
#include "hw/core/qdev-properties.h"
#include "hw/core/irq.h"
#include "hw/nvram/eeprom93xx.h"
#include "system/address-spaces.h"
#include "net/net.h"
#include "pcnet.h"

static bool otrace; /* OLDISA_TRACE=1 in the environment logs the accesses */
typedef struct Old Old;
typedef struct Kind {
    const char *name; uint8_t oui[3]; int iolen; bool eisa;
    uint64_t (*rd)(Old *, unsigned a, unsigned n); void (*wr)(Old *, unsigned a, uint64_t v, unsigned n);
    void (*reset)(Old *); bool (*can)(Old *); void (*rx)(Old *, const uint8_t *, int); void (*init)(Old *);
    uint32_t ram;   /* size of the shared memory */
    bool wide;      /* takes 16-bit accesses itself; otherwise they arrive as two bytes */
} Kind;
struct Old {
    ISADevice isa; NICState *nic; NICConf conf; MemoryRegion io, io2, mr, sysid; const Kind *k;
    uint32_t base, irqn, mem, slot; int irqno; uint8_t prom[32], m[0x10000], r[64]; QEMUTimer *t; eeprom_t *ee;
    /* 8390 */
    uint8_t cr, isr, imr, rcr, tcr, dcr, tsr, rsr, pstart, pstop, bnry, curr, tpsr, par[6], mar[8]; uint16_t tbcr, rsar, rbcr;
    /* 82586 */
    uint32_t scb; uint8_t ia[6], cfg[12]; uint16_t scbst, rfa, rbd; int rus; bool up, inten, latch, run, bus8; int idn; uint8_t idv;
    /* MB86965, NI5010, 3C505 */
    uint8_t txb[4096], bank2[8], node[8], hash[8]; int txn, rxr, rxw, rxleft; uint16_t gp; uint8_t rst, xst, pcb[64], ans[64]; int pn, an, ai, rqh, rqn, rxreq, txw; bool rxact; uint8_t rq[8][24];
    PCNetState pc; int64_t next, wire; QEMUTimer *rxt;
};
static void oirq(Old *o, bool on)
{
    int n = o->irqno; if (n > 0 && n < 16) qemu_set_irq(isa_get_irq(&o->isa, n), on);
}
static void oirqn(Old *o, int n) { if (n != o->irqno) { oirq(o, false); o->irqno = n; } }
static void xmit(Old *o, const uint8_t *b, int n)
{
    if (n < 60 || n > 1514) warn_report("%s: frame of %d B", o->k->name, n); else qemu_send_packet(qemu_get_queue(o->nic), b, n);
}
static bool forme(const uint8_t *mac, const uint8_t *b, bool prom) { return prom || b[0] & 1 || !memcmp(mac, b, 6); }

/* ---------------- 8390 ---------------- */
static void nupd(Old *o) { oirq(o, o->inten && o->isr & o->imr & 0x7f); }
static void nreset(Old *o) { o->cr = 0x21; o->isr = 0x80; o->imr = 0; o->rbcr = 0; nupd(o); }
static uint8_t nrd(Old *o, unsigned a)
{
    if (!a) return o->cr;
    switch (o->cr >> 6) {
    case 0: switch (a) {
        case 1: return o->rsar; case 2: return o->rsar >> 8; case 3: return o->bnry; case 4: return o->tsr; case 7: return o->isr;
        case 8: return o->rsar; case 9: return o->rsar >> 8; case 12: return o->rsr; } return 0;
    case 1: return a < 7 ? o->par[a - 1] : a == 7 ? o->curr : o->mar[a - 8];
    case 2: switch (a) { case 1: return o->pstart; case 2: return o->pstop; case 4: return o->tpsr; case 12: return o->rcr; case 13: return o->tcr; case 14: return o->dcr; case 15: return o->imr; }
    }
    return 0;
}
static void nsend(void *p)
{
    Old *o = p; uint8_t b[2048]; int i;
    if (!(o->cr & 1) && !(o->tcr & 6)) { for (i = 0; i < o->tbcr && i < 2048; i++) b[i] = o->m[(o->tpsr * 256 + i) & 0xffff]; xmit(o, b, o->tbcr); }
    o->tsr = 1; o->isr |= 2; o->cr &= ~4; nupd(o);
}
static void nwr(Old *o, unsigned a, uint8_t v)
{
    if (!a) {
        o->cr = v; if (!(v & 1)) { o->isr &= ~0x80; qemu_flush_queued_packets(qemu_get_queue(o->nic)); } else o->isr |= 0x80;
        if (v & 4) { if (o->t) timer_mod(o->t, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + 20000 + o->tbcr * 800); else nsend(o); }
        if ((v & 0x18) && !(v & 0x20) && !o->rbcr) o->isr |= 0x40;
        nupd(o); return;
    }
    if (o->cr >> 6 == 1) { if (a < 7) o->par[a - 1] = v; else if (a == 7) o->curr = v; else o->mar[a - 8] = v; return; }
    if (o->cr >> 6) return;
    switch (a) {
    case 1: o->pstart = v; break; case 2: o->pstop = v; break; case 3: o->bnry = v; qemu_flush_queued_packets(qemu_get_queue(o->nic)); break;
    case 4: o->tpsr = v; break; case 5: o->tbcr = (o->tbcr & 0xff00) | v; break; case 6: o->tbcr = (o->tbcr & 255) | v << 8; break;
    case 7: o->isr &= ~(v & 0x7f); nupd(o); break;
    case 8: o->rsar = (o->rsar & 0xff00) | v; break; case 9: o->rsar = (o->rsar & 255) | v << 8; break;
    case 10: o->rbcr = (o->rbcr & 0xff00) | v; break; case 11: o->rbcr = (o->rbcr & 255) | v << 8; break;
    case 12: o->rcr = v; break; case 13: o->tcr = v; break; case 14: o->dcr = v; break; case 15: o->imr = v; nupd(o); break;
    }
}
static void nstep(Old *o) { o->rsar++; if (o->rsar == o->pstop << 8) o->rsar = o->pstart << 8; if (o->rbcr && !--o->rbcr) { o->isr |= 0x40; nupd(o); } }
static uint16_t ndr(Old *o, unsigned n) { uint16_t v = 0; unsigned i; if (!o->rbcr) return 0xffff; for (i = 0; i < n; i++) { v |= o->m[o->rsar] << i * 8; nstep(o); } return v; }
static void ndw(Old *o, uint16_t v, unsigned n) { unsigned i; for (i = 0; i < n && o->rbcr; i++) { o->m[o->rsar] = v >> i * 8; nstep(o); } }
static int nfree(Old *o) { int n = o->bnry - o->curr; return (n <= 0 ? n + o->pstop - o->pstart : n) * 256; }
static bool ncan(Old *o) { return !(o->cr & 1) && o->pstop > o->pstart && nfree(o) > 1792; }
static void nrx(Old *o, const uint8_t *b, int n)
{
    int a = o->curr << 8, i, next = o->curr + (n + 4 + 4 + 255) / 256; uint8_t h[4];
    if (!forme(o->par, b, o->rcr & 0x10) || (o->tcr & 6)) return;
    if (next >= o->pstop) next -= o->pstop - o->pstart;
    h[0] = o->rsr = 1 | (b[0] & 1) << 5; h[1] = next; h[2] = (n + 4) & 255; h[3] = (n + 4) >> 8;
    for (i = -4; i < n; i++) { o->m[a & 0xffff] = i < 0 ? h[i + 4] : b[i]; if (++a == o->pstop << 8) a = o->pstart << 8; }
    o->curr = next; o->isr |= 1; nupd(o);
}

/* HP 27247/27250: configuration at +8, data port at +0Ch, 8390 at +10h */
static uint64_t hpr(Old *o, unsigned a, unsigned n)
{
    if (a >= 0x10) return nrd(o, a - 0x10);
    if (a == 12) return ndr(o, n);
    return a < 8 ? o->prom[a] : a == 8 ? o->r[8] : 0xff;
}
static void hpw(Old *o, unsigned a, uint64_t v, unsigned n)
{
    static const int8_t map[8] = { -1, 10, 9, 3, 4, 5, 11, 7 };
    if (a >= 0x10) { if (o->inten) nwr(o, a - 0x10, v); } else if (a == 12) ndw(o, v, n);
    else if (a == 8) { o->r[8] = v; if (!(v & 1)) { o->inten = false; nreset(o); } o->inten = v & 1; oirqn(o, map[v >> 1 & 7]); nupd(o); }
}
static void hpi(Old *o) { o->prom[7] = 0x81; }

/* HP PC LAN Adapter Plus: pages at +8..0Fh */
static uint64_t hppr(Old *o, unsigned a, unsigned n)
{
    uint16_t v = 0; uint8_t pg = o->r[2] & 7, s = 0; int i;
    if (a >= 0x10) return nrd(o, a - 0x10);
    if (a < 2) return n == 2 ? 0x4850 >> 0 : (0x4850 >> a * 8) & 255;
    if (a < 4) v = 0x5300 | pg;
    else if (a < 6) v = o->r[4] | o->r[5] << 8;
    else if (a >= 8 && !pg) {
        if (a >= 12) { uint16_t p = o->r[10] | o->r[11] << 8; for (i = 0; i < n; i++) { v |= o->m[p] << i * 8; if (++p == o->r[47] * 256 + 256) p = o->r[46] << 8; } o->r[10] = p; o->r[11] = p >> 8; return v; }
        return o->r[a];
    } else if (pg == 1) { for (i = 0; i < 6; i++) s += o->prom[i]; return a < 14 ? o->prom[a - 8] : a == 14 ? (uint8_t) ~s : 0; }
    else if (pg == 2) return a == 13 ? o->irqn : o->r[32 + a];
    else return o->r[(pg == 4 ? 48 : 16) + (a & 7)];
    return n == 2 ? v : v >> (a & 1) * 8 & 255;
}
static void hppw(Old *o, unsigned a, uint64_t v, unsigned n)
{
    uint8_t pg = o->r[2] & 7; int i;
    if (a >= 0x10) { nwr(o, a - 0x10, v); return; }
    if (a >= 12 && !pg) { uint16_t p = o->r[8] | o->r[9] << 8; for (i = 0; i < n; i++) o->m[p++] = v >> i * 8; o->r[8] = p; o->r[9] = p >> 8; return; }
    for (i = 0; i < n; i++, a++, v >>= 8) {
        if (a == 4) { if (!(v & 1)) nreset(o); o->r[4] = v; o->inten = v & 4; nupd(o); }
        else if (a < 8) o->r[a] = v; else if (!pg) o->r[a] = v; else if (pg == 2) o->r[32 + a] = v; else if (pg == 4) o->r[48 + (a & 7)] = v;
    }
}

/* ICL EtherTeam16: data port at +400h, interface register at +402h, PROM at remote address 8000h */
static uint64_t etr(Old *o, unsigned a, unsigned n) { return a < 16 ? nrd(o, a) : a == 0x400 ? ndr(o, n) : a == 0x402 ? o->r[2] : 0xff; }
static void etw(Old *o, unsigned a, uint64_t v, unsigned n)
{
    if (a < 16) nwr(o, a, v); else if (a == 0x400) ndw(o, v, n);
    else if (a == 0x402) { o->r[2] = v; if (v & 0x20) nreset(o); o->inten = v & 15; oirqn(o, v & 1 ? 5 : v & 2 ? 9 : v & 4 ? 12 : 15); nupd(o); }
}
static uint64_t et2r(void *p, hwaddr a, unsigned n) { return etr(p, 0x400 + a, n); }
static void et2w(void *p, hwaddr a, uint64_t v, unsigned n) { etw(p, 0x400 + a, v, n); }
static const MemoryRegionOps et2ops = { .read = et2r, .write = et2w, .endianness = DEVICE_LITTLE_ENDIAN, .impl = { .min_access_size = 1, .max_access_size = 2 } };
static void eti(Old *o) { int i; memory_region_init_io(&o->io2, OBJECT(o), &et2ops, o, "ethiie-data", 4); isa_register_ioport(&o->isa, &o->io2, o->base + 0x400); for (i = 0; i < 16; i++) o->m[0x8000 + 2 * i] = o->prom[i]; }

/* SMC 8216 (83C790): LAN address at +8 or, with HWR bit 7, configuration; 8390 at +10h, shared memory */
static uint64_t smr(Old *o, unsigned a, unsigned n)
{
    if (n == 2 && a == 2) { uint16_t v = o->m[o->gp] | o->m[(uint16_t) (o->gp + 1)] << 8; o->gp += 2; if (o->gp == o->pstop << 8) o->gp = o->pstart << 8; return v; }
    if (n == 2) return (smr(o, a, 1) & 255) | (smr(o, a + 1, 1) & 255) << 8;
    if (a >= 0x10) return nrd(o, a - 0x10);
    if (a == 7) return 0x21;
    if (a == 4) return o->r[4] | 0x10;   /* 16-bit slot */
    if (a >= 8 && !(o->r[4] & 0x80)) return (o->r[1] & 15) == 10 ? (a == 9 ? 8 : 0) : o->prom[a - 8];   /* EEPROM row 10: 16-bit slot */
    return o->r[a];
}
static void smw(Old *o, unsigned a, uint64_t v, unsigned n)
{
    if (n == 2 && a == 2) { o->m[o->gp] = v; o->m[(uint16_t) (o->gp + 1)] = v >> 8; o->gp += 2; return; }
    if (n == 2) { smw(o, a, v & 255, 1); smw(o, a + 1, v >> 8, 1); return; }
    if (a == 7) { o->gp = o->gp >> 8 | (v & 255) << 8; return; }
    if (a >= 0x10) { nwr(o, a - 0x10, v); return; }
    if (a >= 8 && !(o->r[4] & 0x80)) return;
    o->r[a] = a == 1 ? v & ~0x40 : v; if (!a && v & 0x80) nreset(o);   /* EEPROM recall finishes at once */
    if (a == 6) { o->inten = v & 1; nupd(o); }
}
static void smi(Old *o)
{
    static const uint8_t im[16] = { [9] = 4, [3] = 8, [5] = 12, [7] = 0x40, [10] = 0x44, [11] = 0x48, [15] = 0x4c }; int i; uint8_t s = 0;
    o->prom[6] = 0x29; for (i = 0; i < 7; i++) s += o->prom[i]; o->prom[7] = ~s;
    o->t = timer_new_ns(QEMU_CLOCK_VIRTUAL, nsend, o);   /* wire speed: its driver starts sending before the whole frame is copied */
    o->r[11] = (o->mem >= 0xe0000 ? 0x40 : 0) | 0x10 | (o->mem >> 13 & 15); o->r[13] = im[o->irqn & 15];
}

/* Mylex LNE390B and Racal-Interlan ES3210: shared memory, 8390 in the slot's ports */
static uint64_t lnr(Old *o, unsigned a, unsigned n)
{
    static const uint8_t id[4] = { 0x35, 0x98, 0, 0x11 }, im[8] = { 15, 12, 11, 10, 9, 7, 5, 3 }; int i;
    if (a < 16) return nrd(o, a);
    if (a >= 0x16 && a < 0x1c) return o->prom[a - 0x16];
    if (a >= 0xc80 && a < 0xc84) return id[a & 3];
    if (a == 0xc90) { for (i = 0; i < 7 && im[i] != o->irqn; i++); return 6 | i << 3; }
    return 0;
}
static void lnw(Old *o, unsigned a, uint64_t v, unsigned n) { if (a < 16) nwr(o, a, v); else if (a == 0xc84) { nreset(o); o->inten = true; } }
static uint64_t esr(Old *o, unsigned a, unsigned n)
{
    static const uint8_t id[4] = { 0x49, 0x29, 1, 1 }, lo[7] = { 3, 4, 5, 6, 7, 9, 10 }; int i;
    if (a >= 0xca0 && a < 0xcb0) return nrd(o, a & 15);
    if (a >= 0xc90 && a < 0xca0) return o->prom[a & 15];
    if (a >= 0xc80 && a < 0xc84) return id[a & 3];
    if (a == 0xcc0) { for (i = 0; i < 7; i++) if (lo[i] == o->irqn) return 1 << i; return 0; }
    if (a == 0xcc1) return 0x80 | (o->irqn == 11 ? 1 : o->irqn == 12 ? 2 : o->irqn == 15 ? 8 : 0);
    return a == 0xcc2 ? (o->mem - 0xc0000) >> 14 : 0;
}
static void esw(Old *o, unsigned a, uint64_t v, unsigned n) { if (a >= 0xca0 && a < 0xcb0) nwr(o, a & 15, v); else if (a == 0xc84 && v & 4) nreset(o); else if (a == 0xc84) o->inten = v & 1; }
static void ilprom(Old *o) { o->prom[6] = 0; o->prom[7] = 0x55; }
static void eisainit(Old *o) { ilprom(o); o->inten = true; }

/* ---------------- 82586 ---------------- */
static uint16_t ir(Old *o, uint32_t a) { a &= o->k->ram - 1; return o->m[a] | o->m[(a + 1) & (o->k->ram - 1)] << 8; }
static void iw(Old *o, uint32_t a, uint16_t v) { a &= o->k->ram - 1; o->m[a] = v; o->m[(a + 1) & (o->k->ram - 1)] = v >> 8; }
static uint32_t i24(Old *o, uint32_t a) { return ir(o, a) | (ir(o, a + 2) & 255) << 16; }
static void iupd(Old *o)
{
    iw(o, o->scb, (o->scbst & 0xf000) | o->rus << 4);
    if (o->k->iolen == 16 && !strcmp(o->k->name, "3c507")) { if (o->scbst & 0xf000) o->latch = true; oirq(o, o->latch && o->inten); }
    else oirq(o, o->scbst & 0xf000 && o->inten);
}
static void ireset(Old *o) { o->up = false; o->rus = 0; o->scbst = 0; o->latch = false; oirq(o, false); }
static void itx(Old *o, uint32_t cb)
{
    uint8_t b[2048]; int n = 0, i, c; uint16_t t = ir(o, cb + 6); uint32_t bs = o->scb & 0xff0000, a;
    if (!(o->cfg[3] & 8)) { for (i = 0; i < 6; i++) b[n++] = o->m[(cb + 8 + i) & (o->k->ram - 1)]; for (i = 0; i < 6; i++) b[n++] = o->ia[i]; for (i = 0; i < 2; i++) b[n++] = o->m[(cb + 14 + i) & (o->k->ram - 1)]; }
    while (t != 0xffff) {
        c = ir(o, bs + t); a = i24(o, bs + t + 4);
        for (i = 0; i < (c & 0x3fff) && n < 2048; i++) b[n++] = o->m[(a + i) & (o->k->ram - 1)];
        if (c & 0x8000) break;
        t = ir(o, bs + t + 2);
    }
    xmit(o, b, n);
}
static void ica(Old *o)
{
    uint32_t sb; uint16_t c, l; int i, k = 0;
    if (!o->run) return;
    if (!o->up) {
        uint32_t p = i24(o, 0xfffffc); if ((o->m[0xfffff6 & (o->k->ram - 1)] & 1) != o->bus8) return;
        if (!(ir(o, p) & 255)) return;
        o->scb = (i24(o, p + 4) + ir(o, p + 2)) & 0xffffff; iw(o, p, 0); o->up = true; o->scbst = 0xa000; iupd(o); return;
    }
    c = ir(o, o->scb + 2); o->scbst &= ~(c & 0xf000); sb = o->scb - (o->scb & 0xffff); iw(o, o->scb + 2, 0);
    if (c & 0x80) { ireset(o); return; }
    if ((c >> 8 & 7) == 1) for (l = ir(o, o->scb + 4); l != 0xffff && k++ < 50; l = ir(o, sb + l + 4)) {
        uint32_t cb = sb + l; uint16_t op = ir(o, cb + 2);
        switch (op & 7) {
        case 1: for (i = 0; i < 6; i++) o->ia[i] = o->m[(cb + 6 + i) & (o->k->ram - 1)]; break;
        case 2: for (i = 0; i < 12; i++) o->cfg[i] = o->m[(cb + 6 + i) & (o->k->ram - 1)]; break;
        case 4: itx(o, cb); break;
        case 5: iw(o, cb + 6, 0x8000); break;
        }
        iw(o, cb, 0xa000); if (op & 0x2000) o->scbst |= 0x8000;
        if (op & 0xc000) { o->scbst |= 0x2000; break; }
    }
    switch (c >> 4 & 7) {
    case 1: o->rfa = ir(o, o->scb + 6); o->rbd = ir(o, sb + o->rfa + 6); o->rus = 4; break;
    case 2: if (o->rus == 1) o->rus = 4; break; case 3: if (o->rus == 4) o->rus = 1; break; case 4: o->rus = 0; break;
    }
    iupd(o); if (o->rus == 4) qemu_flush_queued_packets(qemu_get_queue(o->nic));
}
static bool ican(Old *o) { return o->up && o->rus == 4; }
static void irx(Old *o, const uint8_t *b, int n)
{
    uint32_t sb = o->scb - (o->scb & 0xffff), f = sb + o->rfa, a; int p = 0, sz; bool end = false; uint16_t e;
    if (!forme(o->ia, b, o->cfg[8] & 1)) return;
    iw(o, f + 6, o->rbd);
    while (1) {
        uint32_t d = sb + o->rbd; e = ir(o, d + 8); sz = MIN(e & 0x3fff, n - p); a = i24(o, d + 4);
        for (int i = 0; i < sz; i++) o->m[(a + i) & (o->k->ram - 1)] = b[p + i];
        p += sz; o->rbd = ir(o, d + 2); iw(o, d, sz | 0x4000 | (p == n ? 0x8000 : 0)); end = e & 0x8000;
        if (p == n || end) break;
    }
    iw(o, f, p == n ? 0xa000 : 0x8200); o->scbst |= 0x4000;
    if (ir(o, f + 2) & 0x8000 || end) { o->rus = 2; o->scbst |= 0x1000; } else o->rfa = ir(o, f + 4);
    iupd(o);
}
static uint64_t nir(Old *o, unsigned a, unsigned n) { return a < 8 ? o->prom[a] : 0xff; }
static void niw(Old *o, unsigned a, uint64_t v, unsigned n) { if (!a) ireset(o); else if (a == 1) ica(o); else if (a == 4 || a == 5) { o->inten = a == 5; if (o->up) iupd(o); else oirq(o, false); } }
static void nii(Old *o) { ilprom(o); o->run = o->bus8 = true; }
static void atw(Old *o, unsigned a, uint64_t v, unsigned n) { if (!a) ireset(o); else if (a == 1) ica(o); }
static void ati(Old *o) { o->prom[6] = 2; o->prom[7] = 5; o->run = o->inten = true; }
static uint64_t c7r(Old *o, unsigned a, unsigned n)
{
    static const char s[7] = "*3COM*";
    if (!o->idv) return 0xff;
    if (a < 6) return o->r[6] & 1 ? o->prom[a] : s[a];
    return a == 6 ? o->r[6] : a == 14 ? (o->mem - 0xc0000) >> 12 & 0x18 : a == 15 ? o->irqn : 0;
}
static void c7w(Old *o, unsigned a, uint64_t v, unsigned n)
{
    if (!o->idv) return;
    if (a == 6) { o->r[6] = v; o->run = v & 0x80; o->inten = v & 4; if (!o->run) ireset(o); else oirq(o, o->latch && o->inten); }
    else if (a == 10) { o->latch = false; oirq(o, false); } else if (a == 11) ica(o);
}
static uint64_t idr(void *p, hwaddr a, unsigned n) { return 0xff; }
static void idw(void *p, hwaddr a, uint64_t v, unsigned n)   /* identification sequence at port 100h */
{
    Old *o = p; uint8_t want = 0xff; int i;
    if (!o->idn) { o->idn = !v; return; }
    if (o->idn == 256) { o->idv = !v; o->idn = 0; return; }
    for (i = 1; i < o->idn; i++) want = want << 1 ^ (want & 0x80 ? 0xe7 : 0);
    o->idn = v == want ? o->idn + 1 : !v;
}
static const MemoryRegionOps idops = { .read = idr, .write = idw, .impl = { .min_access_size = 1, .max_access_size = 1 } };
static void c7i(Old *o)
{
    memory_region_init_io(&o->io2, OBJECT(o), &idops, o, "3c507-id", 1); isa_register_ioport(&o->isa, &o->io2, 0x100);
}

/* ---------------- Fujitsu MB86965 ---------------- */
static const uint16_t f_ports[8] = { 0x260, 0x280, 0x2a0, 0x240, 0x340, 0x320, 0x380, 0x300 };
static void fupd(Old *o) { oirq(o, o->r[0] & o->r[2] || o->r[1] & o->r[3]); }
static bool fempty(Old *o) { return o->rxr == o->rxw; }
static uint8_t fget(Old *o) { uint8_t v = o->m[o->rxr]; o->rxr = (o->rxr + 1) & 0x7fff; return v; }
static uint8_t fb(Old *o)
{
    if (!o->rxleft) { if (fempty(o)) return 0; o->rxleft = 4 + ((o->m[(o->rxr + 2) & 0x7fff] | o->m[(o->rxr + 3) & 0x7fff] << 8) + 1) / 2 * 2; }
    o->rxleft--; return fget(o);
}
static uint64_t fr(Old *o, unsigned a, unsigned n)
{
    int b = o->r[7] >> 2 & 3, i; uint64_t v = 0;
    if (b == 2 && a >= 8 && a < 10) { for (i = 0; i < n; i++) v |= (uint64_t) fb(o) << i * 8; if (fempty(o) && !o->rxleft) qemu_flush_queued_packets(qemu_get_queue(o->nic)); return v; }
    if (a == 5) return (o->r[5] & ~0x40) | (fempty(o) ? 0x40 : 0);
    if (a == 4) return (o->r[4] & 15);
    if (a < 8) return o->r[a];
    if (a < 16) return b == 0 ? o->node[a - 8] : b == 1 ? o->hash[a - 8] : o->bank2[a - 8];
    if (a == 17) return eeprom93xx_read(o->ee) ? 0x80 : 0;
    if (a == 19) return o->r[19];
    return a >= 24 && a < 30 ? o->prom[a - 24] : 0;
}
static void fw(Old *o, unsigned a, uint64_t v, unsigned n)
{
    int b = o->r[7] >> 2 & 3, i;
    if (b == 2 && a >= 8 && a < 10) { for (i = 0; i < n && o->txn < 4096; i++) o->txb[o->txn++] = v >> i * 8; return; }
    for (i = 0; i < n; i++, a++, v >>= 8) {
        uint8_t x = v;
        if (a < 2) { o->r[a] &= ~x; fupd(o); }
        else if (a < 8) { o->r[a] = x; if (a < 4) fupd(o); if (a == 6) { o->txn = 0; if (x & 0x80) { o->rxr = o->rxw = o->rxleft = 0; } else qemu_flush_queued_packets(qemu_get_queue(o->nic)); } }
        else if (a < 16) {
            if (!b) o->node[a - 8] = x; else if (b == 1) o->hash[a - 8] = x; else o->bank2[a - 8] = x;
            if (b == 2 && a == 10 && x & 0x80) {
                int p = 0, c, k = x & 0x7f; while (k-- && p + 2 <= o->txn) { c = o->txb[p] | o->txb[p + 1] << 8; if (o->r[4] & 2) xmit(o, o->txb + p + 2, c); p += 2 + (c + 1) / 2 * 2; }
                o->txn = 0; o->r[0] |= 0x80; fupd(o);
            }
            if (b == 2 && a == 14 && x & 4) { while (o->rxleft) { fget(o); o->rxleft--; } o->bank2[6] &= ~4; }
        } else if (a == 16 || a == 17) { o->r[a] = x; eeprom93xx_write(o->ee, o->r[16] >> 5 & 1, o->r[16] >> 6 & 1, o->r[17] >> 7); }
    }
}
static void freset(Old *o)
{
    memset(o->r, 0, 8); o->r[4] = 6; o->r[5] = 0x41; o->r[6] = 0xb6; o->r[7] = 0xe0; o->rxr = o->rxw = o->rxleft = o->txn = 0; fupd(o);
}
static bool fcan(Old *o) { return !(o->r[6] & 0x80) && ((o->rxw - o->rxr) & 0x7fff) < 0x7000; }
static void frx(Old *o, const uint8_t *b, int n)
{
    uint8_t h[4] = { 0x20, 0, n & 255, n >> 8 }; int i;
    if (!(o->r[5] & 3) || !forme(o->node, b, (o->r[5] & 3) == 3)) return;
    for (i = -4; i < (n + 1) / 2 * 2; i++) { o->m[o->rxw] = i < 0 ? h[i + 4] : i < n ? b[i] : 0; o->rxw = (o->rxw + 1) & 0x7fff; }
    o->r[1] |= 0x80; fupd(o);
}
static void fi(Old *o)
{
    static const uint8_t im[4] = { 3, 4, 5, 9 }; uint16_t *w; int i, c = 0x38;
    for (i = 0; i < 8; i++) if (f_ports[i] == o->base) c |= i;
    for (i = 0; i < 4; i++) if (im[i] == o->irqn) c |= i << 6;
    o->ee = eeprom93xx_new(DEVICE(o), 64); w = eeprom93xx_data(o->ee); o->r[19] = c; w[0] = c << 8; w[12] = 0x48;
    for (i = 0; i < 3; i++) w[4 + i] = o->prom[2 * i] << 8 | o->prom[2 * i + 1];
}

/* ---------------- NI6510: LANCE that takes the ISA bus ---------------- */
static void pcr(void *d, hwaddr a, uint8_t *b, int n, int s) { address_space_read(&address_space_memory, a & 0xffffff, MEMTXATTRS_UNSPECIFIED, b, n); }
static void pcw(void *d, hwaddr a, uint8_t *b, int n, int s) { address_space_write(&address_space_memory, a & 0xffffff, MEMTXATTRS_UNSPECIFIED, b, n); }
static uint64_t n6r(Old *o, unsigned a, unsigned n)
{
    static const uint8_t im[4] = { 9, 12, 15, 5 }; int i;
    if (a >= 8) return o->prom[a - 8];
    if (a == 5) { for (i = 0; i < 3 && im[i] != o->irqn; i++); return i << 2 | 2; }   /* DMA 5 */
    return a < 6 ? pcnet_ioport_readw(&o->pc, a) >> (n == 1 ? (a & 1) * 8 : 0) : 0xff;
}
static void n6w(Old *o, unsigned a, uint64_t v, unsigned n) { if (a == 4) pcnet_h_reset(&o->pc); else if (a < 4 && n == 2) pcnet_ioport_writew(&o->pc, a, v); }
static NetClientInfo pcinfo = { .type = NET_CLIENT_DRIVER_NIC, .size = sizeof(NICState), .receive = pcnet_receive, .link_status_changed = pcnet_set_link_status };
static void n6i(Old *o)
{
    ilprom(o); o->pc.conf = o->conf; o->pc.phys_mem_read = pcr; o->pc.phys_mem_write = pcw; o->pc.irq = isa_get_irq(&o->isa, o->irqn);
    memcpy(o->pc.conf.macaddr.a, o->prom, 6); pcnet_common_init(DEVICE(o), &o->pc, &pcinfo);
}
static void n6reset(Old *o) { pcnet_h_reset(&o->pc); }

/* ---------------- NI5010 ---------------- */
static void n5arm(Old *o);
static uint8_t n5stat(Old *o) { return 7 ^ (o->rst & o->r[3] ? 2 : 0) ^ (o->xst & o->r[1] ? 1 : 0); }
static void n5upd(Old *o) { oirq(o, (n5stat(o) & 3) != 3); }
static uint64_t n5r(Old *o, unsigned a, unsigned n)
{
    switch (a) {
    case 0: return o->xst; case 2: return o->rst; case 0x10: return o->rxw; case 0x11: return o->rxw >> 8;
    case 0x13: return n5stat(o) | (o->r[0x12] & 0x40 ? 0x20 : 0);
    case 0x14: return o->m[o->gp++ & 0x7ff]; case 0x16: return o->gp < 32 ? o->prom[o->gp] : 0xff;
    }
    return 0;
}
static void n5w(Old *o, unsigned a, uint64_t v, unsigned n)
{
    switch (a) {
    case 0: o->xst &= ~v; break; case 2: o->rst &= ~v; break;
    case 0x10: o->gp = (o->gp & 0xff00) | (v & 255); break; case 0x11: o->gp = (o->gp & 255) | v << 8; break;
    case 0x12:
        o->r[a] = v;
        if (v & 0x20) { int c = 0x800 - (o->gp & 0x7ff); if (o->r[4] & 2) xmit(o, o->txb + 0x800 - c, c); o->xst |= 0xa0; o->r[a] &= ~0x20; }
        if (v & 0x40) n5arm(o);
        break;
    case 0x15: o->txb[o->gp++ & 0x7ff] = v; break;
    case 0x17: o->rst = o->xst = 0; memset(o->r, 0, 32); break;
    default: if (a >= 8 && a < 14) o->node[a - 8] = v; if (a < 32) o->r[a] = v;
    }
    n5upd(o);
}
/* one buffer, so timing matters: after arming, the next frame needs its time on a 10 Mbit/s wire */
static void n5arm(Old *o) { o->next = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + 1250000; timer_mod(o->t, o->next); }
static void n5tick(void *p) { Old *o = p; qemu_flush_queued_packets(qemu_get_queue(o->nic)); }
static bool n5can(Old *o) { return o->r[0x12] & 0x40 && !(o->r[6] & 0x80) && o->r[5] & 3 && qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) >= o->next; }
static void n5rx(Old *o, const uint8_t *b, int n)
{
    if (!forme(o->node, b, (o->r[5] & 3) == 3)) return;
    memcpy(o->m, b, n); o->rxw = n; o->rst |= 0x80; o->r[0x12] &= ~0x40; n5upd(o);
}
static void n5i(Old *o) { ilprom(o); o->prom[8] = 0xaa; o->t = timer_new_ns(QEMU_CLOCK_VIRTUAL, n5tick, o); }

/* ---------------- 3C505: commands and answers through a byte register, frames through a word register ---------------- */
static void c5upd(Old *o) { oirq(o, o->ai < o->an && o->r[6] & 4); }
static void c5push(Old *o, int cmd, const uint8_t *d, int n)
{
    if (o->rqn < 8) { uint8_t *q = o->rq[(o->rqh + o->rqn++) & 7]; q[0] = cmd; q[1] = n; memcpy(q + 2, d, n); }
}
static void c5pump(Old *o)      /* next answer, once the last one and its data have been taken */
{
    uint8_t *q = o->rq[o->rqh];
    if (o->ai >= o->an && !o->rxact && o->rqn && !o->pn && !(o->r[6] & 0x13)) {
        o->an = q[1] + 2; memcpy(o->ans, q, o->an); o->ans[o->an] = o->an; o->an++; o->ai = 0; o->rxact = q[0] == 0x38; o->rqh = (o->rqh + 1) & 7; o->rqn--;
    }
    c5upd(o);
}
static void c5go(Old *o)
{
    static const uint8_t ok[8]; int n = o->pcb[6] | o->pcb[7] << 8;
    switch (o->pcb[0]) {
    case 2: case 0x10: c5push(o, o->pcb[0] + 0x30, ok, 2); break;
    case 3: c5push(o, 0x33, o->prom, 6); break;
    case 8: o->rxreq++; break;
    case 9: o->txw = (n + 1) / 2; o->tbcr = n; o->txn = 0; break;
    }
    o->pn = 0; c5pump(o); qemu_flush_queued_packets(qemu_get_queue(o->nic));
}
static uint64_t c5r(Old *o, unsigned a, unsigned n)
{
    if (a == 2) return 0x40 | (o->r[6] & 0x10) | (o->r[6] & 0x10 && !o->rxw ? 0 : 0x80) | (o->r[7] ? o->r[7] : o->ai < o->an ? 0x20 | (o->ai == o->an - 1 ? 3 : 0) : 0);
    if (a == 0 && o->ai < o->an) { uint8_t v = o->ans[o->ai++]; oirq(o, false); c5pump(o); if (o->ai >= o->an) qemu_flush_queued_packets(qemu_get_queue(o->nic)); return v; }
    if (a == 4 && n == 2 && o->rxw) { uint16_t v = o->m[o->rxr] | o->m[o->rxr + 1] << 8; o->rxr += 2; o->rxw--; return v; }
    return a == 6 ? o->r[6] : 0;
}
static void c5w(Old *o, unsigned a, uint64_t v, unsigned n)
{
    if (a == 6) {
        if ((v & 0xc0) == 0xc0) { o->pn = o->an = o->ai = o->rqn = o->rxreq = o->txw = o->rxw = 0; o->rxact = false; o->r[7] = 0; }
        if (!(v & 3) && o->r[7]) { int k = o->r[7]; o->r[7] = 0; if (k == 1 && o->pn) { o->r[6] = v; c5go(o); } o->pn = 0; }
        if (o->r[6] & 0x10 && !(v & 0x10) && !o->rxw) o->rxact = false;
        o->r[6] = v; c5pump(o); qemu_flush_queued_packets(qemu_get_queue(o->nic));
    } else if (!a) { if ((o->r[6] & 3) == 3) o->r[7] = v == o->pn ? 1 : 2; else if (o->pn < 64) o->pcb[o->pn++] = v; }
    else if (a == 4 && n == 2 && o->txw) {
        o->txb[o->txn++] = v; o->txb[o->txn++] = v >> 8;
        if (!--o->txw) { uint8_t d[8] = { 0 }; xmit(o, o->txb, o->tbcr); c5push(o, 0x39, d, 8); c5pump(o); }
    }
}
static bool c5can(Old *o) { return o->rxreq && !o->rxw && !o->rxact && !o->rqn && o->ai >= o->an && !(o->r[6] & 0x13); }
static void c5rx(Old *o, const uint8_t *b, int n)
{
    uint8_t d[16] = { [4] = n, n >> 8, n, n >> 8 };
    if (!forme(o->prom, b, false)) return;
    memcpy(o->m, b, n); o->m[n] = 0; o->rxr = 0; o->rxw = (n + 1) / 2; o->rxreq--; c5push(o, 0x38, d, 16); c5pump(o);
}

/* ---------------- common part ---------------- */
static const Kind kinds[] = {
    { "hppclan", { 8, 0, 9 }, 32, false, hpr, hpw, nreset, ncan, nrx, hpi, 0, true }, { "hpplus", { 8, 0, 9 }, 32, false, hppr, hppw, nreset, ncan, nrx, NULL, 0, true },
    { "ethiie", { 0, 0, 0x4b }, 16, false, etr, etw, nreset, ncan, nrx, eti }, { "smcultra", { 0, 0, 0xc0 }, 32, false, smr, smw, nreset, ncan, nrx, smi, 0x4000, true },
    { "lne390", { 0, 0x80, 0xe5 }, 0xd00, true, lnr, lnw, nreset, ncan, nrx, eisainit, 0x8000 }, { "es3210", { 2, 7, 1 }, 0xd00, true, esr, esw, nreset, ncan, nrx, eisainit, 0x4000 },
    { "ni5210", { 2, 7, 1 }, 16, false, nir, niw, ireset, ican, irx, nii, 0x2000 }, { "attlan", { 8, 0, 0x6a }, 16, false, nir, atw, ireset, ican, irx, ati, 0x4000 },
    { "3c507", { 2, 0x60, 0x8c }, 16, false, c7r, c7w, ireset, ican, irx, c7i, 0x8000 },
    { "at1700", { 0, 0, 0xf4 }, 32, false, fr, fw, freset, fcan, frx, fi, 0, true }, { "dk86965", { 0, 0, 0x0e }, 32, false, fr, fw, freset, fcan, frx, fi, 0, true },
    { "ni6510", { 2, 7, 1 }, 16, false, n6r, n6w, n6reset, NULL, NULL, n6i, 0, true }, { "ni5010", { 2, 7, 1 }, 32, false, n5r, n5w, NULL, n5can, n5rx, n5i },
    { "3c505", { 2, 0x60, 0x8c }, 16, false, c5r, c5w, NULL, c5can, c5rx, NULL, 0, true },
};
static uint64_t ord(void *p, hwaddr a, unsigned n)
{
    Old *o = p; uint64_t v = o->k->wide || n == 1 ? o->k->rd(o, a, n) : (o->k->rd(o, a, 1) & 255) | (o->k->rd(o, a + 1, 1) & 255) << 8;
    if (otrace) fprintf(stderr, "r%u %x -> %x\n", n, (int) a, (int) v);
    return v;
}
static void owr(void *p, hwaddr a, uint64_t v, unsigned n)
{
    Old *o = p; if (otrace) fprintf(stderr, "w%u %x <- %x\n", n, (int) a, (int) v);
    if (o->k->wide || n == 1) o->k->wr(o, a, v, n); else { o->k->wr(o, a, v & 255, 1); o->k->wr(o, a + 1, v >> 8, 1); }
}
static const MemoryRegionOps oops = { .read = ord, .write = owr, .endianness = DEVICE_LITTLE_ENDIAN, .impl = { .min_access_size = 1, .max_access_size = 2 } };
static bool omoff(Old *o) { return o->k->init == smi && !(o->r[0] & 0x40); }   /* Ultra: the memory can be switched off */
static uint64_t omr(void *p, hwaddr a, unsigned n) { Old *o = p; return omoff(o) ? 0xff : o->m[a]; }
static void omw(void *p, hwaddr a, uint64_t v, unsigned n) { Old *o = p; if (!omoff(o)) o->m[a] = v; }
static const MemoryRegionOps omops = { .read = omr, .write = omw, .endianness = DEVICE_LITTLE_ENDIAN, .impl = { .min_access_size = 1, .max_access_size = 1 } };
static uint64_t sysr(void *p, hwaddr a, unsigned n) { static const uint8_t id[4] = { 0x49, 0x29, 0x04, 0x01 }; return id[a & 3]; }
static void sysw(void *p, hwaddr a, uint64_t v, unsigned n) { }
static const MemoryRegionOps sysops = { .read = sysr, .write = sysw, .impl = { .min_access_size = 1, .max_access_size = 1 } };

/* frames arrive at 10 Mbit/s: these cards hold only a few of them */
static void otick(void *p) { Old *o = p; if (otrace) fprintf(stderr, "tick\n"); qemu_flush_queued_packets(qemu_get_queue(o->nic)); }
static bool oready(Old *o)
{
    if (!o->k->can || !o->k->can(o)) return false;
    if (qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) >= o->wire) return true;
    timer_mod(o->rxt, o->wire); return false;
}
static bool ocan(NetClientState *nc) { return oready(qemu_get_nic_opaque(nc)); }
static ssize_t orx(NetClientState *nc, const uint8_t *b, size_t n)
{
    Old *o = qemu_get_nic_opaque(nc); uint8_t t[2048] = { 0 };
    bool r = oready(o);
    if (otrace) fprintf(stderr, "frame %d %s\n", (int) n, r ? "in" : "waits");
    if (!r) return 0;   /* a queue flush does not ask first */
    o->wire = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + 20000 + n * 800;
    if (n > 1514) return n;
    memcpy(t, b, n); o->k->rx(o, t, MAX(n, 60)); return n;
}
static NetClientInfo oinfo = { .type = NET_CLIENT_DRIVER_NIC, .size = sizeof(NICState), .can_receive = ocan, .receive = orx };
static void orealize(DeviceState *d, Error **e)
{
    Old *o = (Old *) d; int i; const char *tn = object_get_typename(OBJECT(d));
    for (i = 0; i < ARRAY_SIZE(kinds); i++) if (!strcmp(kinds[i].name, tn)) o->k = &kinds[i];
    qemu_macaddr_default_if_unset(&o->conf.macaddr); memcpy(o->conf.macaddr.a, o->k->oui, 3); memset(o->prom, 0, 32); memcpy(o->prom, o->conf.macaddr.a, 6);
    o->irqno = o->irqn; o->rxt = timer_new_ns(QEMU_CLOCK_VIRTUAL, otick, o);
    if (o->k->iolen && o->k->init != n6i) { o->nic = qemu_new_nic(&oinfo, &o->conf, tn, d->id, &d->mem_reentrancy_guard, o); qemu_format_nic_info_str(qemu_get_queue(o->nic), o->conf.macaddr.a); }
    if (o->k->init) o->k->init(o);
    memory_region_init_io(&o->io, OBJECT(o), &oops, o, tn, o->k->iolen);
    isa_register_ioport(&o->isa, &o->io, o->k->eisa ? o->slot << 12 : o->base);
    if (o->k->eisa) { memory_region_init_io(&o->sysid, OBJECT(o), &sysops, o, "eisa-sysid", 4); isa_register_ioport(&o->isa, &o->sysid, 0xc80); }
    if (o->k->ram) { memory_region_init_io(&o->mr, OBJECT(o), &omops, o, tn, o->k->ram); memory_region_add_subregion_overlap(get_system_memory(), o->mem, &o->mr, 100); }
}
static void oreset(DeviceState *d) { Old *o = (Old *) d; if (o->k->reset) o->k->reset(o); }
static const Property oprops[] = {
    DEFINE_NIC_PROPERTIES(Old, conf), DEFINE_PROP_UINT32("iobase", Old, base, 0x300), DEFINE_PROP_UINT32("irq", Old, irqn, 5),
    DEFINE_PROP_UINT32("mem", Old, mem, 0xd0000), DEFINE_PROP_UINT32("slot", Old, slot, 2),
};
static void oclass(ObjectClass *k, const void *id)
{
    DeviceClass *d = DEVICE_CLASS(k);
    d->realize = orealize; device_class_set_props(d, oprops); device_class_set_legacy_reset(d, oreset); set_bit(DEVICE_CATEGORY_NETWORK, d->categories);
}
static void oregister(void)
{
    otrace = getenv("OLDISA_TRACE") != NULL;
    static TypeInfo t = { .parent = TYPE_ISA_DEVICE, .instance_size = sizeof(Old), .class_init = oclass };
    for (int i = 0; i < ARRAY_SIZE(kinds); i++) { t.name = kinds[i].name; type_register_static(&t); }
}
type_init(oregister)
