/*
 * Intel EtherExpress PRO/10 (epro10) and PRO/10+ Plug and Play (epro10p), 82595 chip, for QEMU.
 * Only for testing detection and the prebuilt EPROPKT driver; registers as described by Linux (eepro.c) and the Crynwr sources.
 */
#include "qemu/osdep.h"
#include "qemu/error-report.h"
#include "qemu/timer.h"
#include "qemu/module.h"
#include "hw/isa/isa.h"
#include "hw/core/qdev-properties.h"
#include "hw/core/irq.h"
#include "hw/nvram/eeprom93xx.h"
#include "net/net.h"
#include "isapnp.h"

enum { RX_INT = 2, TX_INT = 4, EXEC_INT = 8, DONE = 8, GOOD = 0x2000 };
typedef struct Epro {
    ISADevice isa; NICState *nic; NICConf conf; MemoryRegion io; eeprom_t *ee; QEMUTimer *txt; Pnp pnp; qemu_irq line;
    uint32_t base, intsel; bool plus, on, rxon, resume; uint8_t ram[0x8000], r1[16], r2[16], bank, st, mask, rr, cmd, last, r8;
    uint16_t bar, stop, xbar, host, xcur; int irqno;
} Epro;

static int epro_irq(Epro *e)
{
    uint16_t m = e->plus ? 0x1eb8 : 0x0c2c; int i, n = e->r1[2] & 7;
    for (i = 0; i < 16; i++) if (m >> i & 1 && !n--) return i == 2 ? 9 : i;
    return -1;
}
static void upd(Epro *e)
{
    int n = epro_irq(e);
    if (n != e->irqno) { if (e->irqno > 0) qemu_irq_lower(isa_get_irq(&e->isa, e->irqno)); e->irqno = n; }
    if (n > 0) qemu_set_irq(isa_get_irq(&e->isa, n), e->on && e->r1[1] & 0x80 && e->st & ~e->mask & 15);
}
static uint16_t step(Epro *e, uint16_t a, int n)   /* the pointer wraps within the area it is in */
{
    while (n--) {
        a++;
        if (!(a & 0xff)) {
            if ((uint8_t) (a >> 8) == (uint8_t) (e->r1[9] + 1)) a = e->r1[8] << 8;
            else if ((uint8_t) (a >> 8) == (uint8_t) (e->r1[11] + 1)) a = e->r1[10] << 8;
        }
    }
    return a;
}
static uint8_t rb(Epro *e, uint16_t a) { return e->ram[a & 0x7fff]; }
static uint16_t ramr(Epro *e, uint16_t a) { return rb(e, a) | rb(e, step(e, a, 1)) << 8; }
static void ramw(Epro *e, uint16_t a, uint16_t v) { e->ram[a & 0x7fff] = v; e->ram[step(e, a, 1) & 0x7fff] = v >> 8; }

static void txdone(void *o)   /* the data is read only now: overwriting the buffer too early corrupts the frame */
{
    Epro *e = o; uint8_t b[2048]; uint16_t a = e->xcur, c = ramr(e, step(e, a, 6)), n = c & 0x3fff, p = step(e, a, 8); int i;
    if (e->cmd == 4) {
        for (i = 0; i < n && i < sizeof(b); i++, p = step(e, p, 1)) b[i] = rb(e, p);
        if (!(e->r2[2] & 0x10)) memcpy(b + 6, e->r2 + 4, 6);
        if (n >= 60 && n <= 1514) qemu_send_packet(qemu_get_queue(e->nic), b, n); else warn_report("epro10: frame of %d B", n);
    }
    ramw(e, a, ramr(e, a) | 0x80); ramw(e, step(e, a, 2), GOOD); e->last = e->cmd;
    if (e->cmd == 4 && c & 0x8000) { e->xcur = ramr(e, step(e, a, 4)); timer_mod(e->txt, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + 200000); return; }
    e->st = (e->st & 15) | (e->cmd == 4 ? TX_INT : EXEC_INT); e->cmd = 0; upd(e);
}
static void reset(Epro *e, bool full)
{
    timer_del(e->txt); e->st = 0; e->cmd = e->last = 0; e->rxon = false;
    if (full) { memset(e->r1, 0, 16); memset(e->r2, 0, 16); e->r1[1] = 2; e->r1[9] = 0x5f; e->r1[10] = 0x60; e->r1[11] = 0x7f; e->mask = 15; e->r2[10] = 0x40; e->bank = 0; }
    upd(e);
}
static void command(Epro *e, uint8_t v)
{
    e->bank = v >> 6;
    switch (v & 0x1f) {
    case 0: break;
    case 3: case 4:
        if (e->cmd) { error_report("epro10: command while the previous one is running"); break; }
        e->cmd = v & 0x1f; e->st |= 0x10; e->xcur = e->xbar;
        timer_mod(e->txt, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + 100000); break;
    case 7: e->last = 7; e->st |= EXEC_INT; upd(e); break;
    case 8: e->rxon = true; qemu_flush_queued_packets(qemu_get_queue(e->nic)); break;
    case 0xa: case 0xb: e->rxon = false; break;
    case 0xe: reset(e, true); break;
    case 0x1e: reset(e, false); break;
    default: error_report("epro10: unknown command %02x", v);
    }
}
static uint16_t dport(Epro *e, bool wr, uint16_t v, int n)   /* window onto the card memory */
{
    uint16_t r = 0;
    for (int i = 0; i < n; i++, e->host = step(e, e->host, 1)) { if (wr) e->ram[e->host & 0x7fff] = v >> i * 8; else r |= rb(e, e->host) << i * 8; }
    return r;
}
static uint8_t rd8(Epro *e, int a)
{
    if (a == 0) return e->bank == 0 ? e->last : e->bank << 6;
    if (e->bank == 1) return e->r1[a];
    if (e->bank == 2) return a == 10 ? (e->r2[10] & ~8) | (eeprom93xx_read(e->ee) ? 8 : 0) : e->r2[a];
    switch (a) {
    case 1: return e->st;
    case 2: e->rr += 0x40; return 0x24 | (uint8_t) (e->rr - 0x40);
    case 3: return e->mask;
    case 4: return e->bar; case 5: return e->bar >> 8; case 6: return e->stop; case 7: return e->stop >> 8;
    case 8: return e->r8; case 10: return e->xbar; case 11: return e->xbar >> 8; case 12: return e->host; case 13: return e->host >> 8;
    }
    return 0xff;
}
static void wr8(Epro *e, int a, uint8_t v)
{
#define LO(x) x = (x & 0xff00) | v
#define HI(x) x = (x & 0xff) | v << 8
    if (a == 0) { command(e, v); return; }
    if (e->bank == 1) { e->r1[a] = v; upd(e); return; }
    if (e->bank == 2) { e->r2[a] = v; if (a == 10) eeprom93xx_write(e->ee, !!(v & 2), v & 1, !!(v & 4)); return; }
    switch (a) {
    case 1: e->st &= ~(v & 15); upd(e); break;
    case 3: e->mask = v; upd(e); break;
    case 4: LO(e->bar); break; case 5: HI(e->bar); break;
    case 6: LO(e->stop); break; case 7: HI(e->stop); qemu_flush_queued_packets(qemu_get_queue(e->nic)); break;
    case 8: e->r8 = v; break;
    case 10: LO(e->xbar); break; case 11: HI(e->xbar); break; case 12: LO(e->host); break; case 13: HI(e->host); break;
    }
}
static uint64_t eread(void *o, hwaddr a, unsigned n)
{
    Epro *e = o; uint32_t v = 0;
    if (e->bank == 0 && e->mask & 0x10 && a >= 12) { v = dport(e, false, 0, 2); return n == 4 ? v | dport(e, false, 0, 2) << 16 : v; }
    if (e->bank == 0 && a >= 14) return dport(e, false, 0, n);
    for (int i = 0; i < n; i++) v |= (uint32_t) rd8(e, (a + i) & 15) << i * 8;
    return v;
}
static void ewrite(void *o, hwaddr a, uint64_t v, unsigned n)
{
    Epro *e = o;
    if (e->bank == 0 && e->mask & 0x10 && a >= 12) { dport(e, true, v, 2); if (n == 4) dport(e, true, v >> 16, 2); return; }
    if (e->bank == 0 && a >= 14) { dport(e, true, v, n); return; }
    if (a == 0) { command(e, v); return; }   /* word to register 0: the high byte is the status register (zero) */
    for (int i = 0; i < n; i++) wr8(e, (a + i) & 15, v >> i * 8);
}
static const MemoryRegionOps eops = { .read = eread, .write = ewrite, .endianness = DEVICE_LITTLE_ENDIAN, .impl = { .min_access_size = 1, .max_access_size = 4 } };

static int room(Epro *e) { int s = (e->r1[9] - e->r1[8] + 1) << 8, f = e->stop - e->bar; return f <= 0 ? f + s : f; }
static bool ecan(NetClientState *nc) { Epro *e = qemu_get_nic_opaque(nc); return e->rxon && room(e) > 1514 + 32; }
static ssize_t erx(NetClientState *nc, const uint8_t *b, size_t n)
{
    Epro *e = qemu_get_nic_opaque(nc); uint16_t a = e->bar, p, nx; static const uint8_t ff[6] = { 255, 255, 255, 255, 255, 255 };
    if (!(e->r2[2] & 1) && memcmp(b, e->r2 + 4, 6) && (memcmp(b, ff, 6) || e->r2[2] & 2)) return n;
    if (n > 1514) return n;
    size_t l = n < 60 ? 60 : n; p = step(e, a, 8);
    for (int i = 0; i < l; i++, p = step(e, p, 1)) e->ram[p & 0x7fff] = i < n ? b[i] : 0;
    if (p & 1) p = step(e, p, 1);
    nx = p; ramw(e, nx, 0); ramw(e, step(e, a, 2), GOOD); ramw(e, step(e, a, 4), nx); ramw(e, step(e, a, 6), l); ramw(e, a, DONE);
    e->bar = nx; e->st |= RX_INT; upd(e); return n;
}
static NetClientInfo einfo = { .type = NET_CLIENT_DRIVER_NIC, .size = sizeof(NICState), .can_receive = ecan, .receive = erx };
static void eact(void *o, bool on, uint16_t base, uint8_t irq)
{
    Epro *e = o;
    if (e->on) { e->on = false; upd(e); memory_region_del_subregion(isa_address_space_io(&e->isa), &e->io); }
    if (on) { memory_region_add_subregion(isa_address_space_io(&e->isa), base, &e->io); e->on = true; }
}
static void ereset(DeviceState *d) { reset((Epro *) d, true); }
static void erealize(DeviceState *d, Error **x)
{
    Epro *e = (Epro *) d; uint8_t *m; uint16_t *w, s = 0; static const uint8_t id[4] = { 0x25, 0xd4, 0x10, 0x30 };
    e->plus = !strcmp(object_get_typename(OBJECT(d)), "epro10p"); e->irqno = -1;
    qemu_macaddr_default_if_unset(&e->conf.macaddr); m = e->conf.macaddr.a; m[0] = 0; m[1] = 0xaa; m[2] = 0;
    e->ee = eeprom93xx_new(d, 64); w = eeprom93xx_data(e->ee); memset(w, 0, 128);
    w[0] = e->base << 4 | (e->plus ? 1 : 0); w[1] = 0x80 | e->intsel; w[2] = m[4] << 8 | m[5]; w[3] = m[2] << 8 | m[3]; w[4] = m[0] << 8 | m[1];
    w[5] = 0; w[6] = 1; w[7] = e->plus ? 0x1eb8 : 0x0c2c;
    for (int i = 0; i < 63; i++) s += w[i];
    w[63] = 0xbaba - s;
    e->txt = timer_new_ns(QEMU_CLOCK_VIRTUAL, txdone, e);
    memory_region_init_io(&e->io, OBJECT(d), &eops, e, "epro10", 16);
    e->nic = qemu_new_nic(&einfo, &e->conf, object_get_typename(OBJECT(d)), d->id, &d->mem_reentrancy_guard, e);
    qemu_format_nic_info_str(qemu_get_queue(e->nic), m);
    e->pnp.o = e; e->pnp.activate = eact;
    if (e->plus) pnp_init(&e->pnp, &e->isa, id, 0x200, 0x3f0, 0x10, 0x10, 0x1eb8); else eact(e, true, e->base, 0);
}
static const Property eprops[] = { DEFINE_NIC_PROPERTIES(Epro, conf), DEFINE_PROP_UINT32("iobase", Epro, base, 0x300), DEFINE_PROP_UINT32("intsel", Epro, intsel, 3) };
static void eclass(ObjectClass *k, const void *data)
{
    DeviceClass *d = DEVICE_CLASS(k);
    d->realize = erealize; device_class_set_props(d, eprops); device_class_set_legacy_reset(d, ereset); set_bit(DEVICE_CATEGORY_NETWORK, d->categories);
}
static const TypeInfo etypes[] = {
    { .name = "epro10", .parent = TYPE_ISA_DEVICE, .instance_size = sizeof(Epro), .class_init = eclass },
    { .name = "epro10p", .parent = TYPE_ISA_DEVICE, .instance_size = sizeof(Epro), .class_init = eclass } };
DEFINE_TYPES(etypes)
