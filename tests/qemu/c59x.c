/*
 * 3Com 3C590/3C595 (PCI), 3C592/3C597 (EISA) and 3C515 (ISA) cards for QEMU, only for testing the C59XPKT driver.
 * A wrapper around the "Vortex" chip model from 86Box (net_3c59x_eisa.c, Michael Pratte, GPL-2.0-or-later).
 */
#include "qemu/osdep.h"
#include "qemu/error-report.h"
#include "qemu/timer.h"
#include "qemu/module.h"
#include "hw/pci/pci_device.h"
#include "hw/isa/isa.h"
#include "hw/core/qdev-properties.h"
#include "hw/core/irq.h"
#include "net/net.h"
#include "net/eth.h"
#include "isapnp.h"

/* ---- 86Box stand-in ---- */
typedef struct { const char *description; int value; } device_config_selection_t;
typedef struct { int min, max, step; } device_config_spinner_t;
typedef struct { const char *name; } device_config_bios_t;
typedef struct device_config_t {
    const char *name, *description; int type; const char *default_string; int default_int; const char *file_filter;
    device_config_spinner_t spinner; device_config_selection_t selection[32]; device_config_bios_t bios[2];
} device_config_t;
typedef struct device_t {
    const char *name, *internal_name; uint32_t flags; uintptr_t local; void *(*init)(const struct device_t *);
    void (*close)(void *); void (*reset)(void *); int (*available)(void); void (*speed_changed)(void *);
    void (*force_redraw)(void *); const device_config_t *config; const char *alias;
} device_t;
typedef struct netcard_t { uint32_t link_state; double byte_period; } netcard_t;
enum { CONFIG_END, CONFIG_MAC, CONFIG_SELECTION };
#define DEVICE_EISA 0
#define NET_MAX_FRAME 1518
#define NET_LINK_DOWN 1
#define NET_LINK_TEMP_DOWN 2
#define NET_PERIOD_100M 0.08
#define TIMER_USEC (1000ULL << 32)
#define tsc ((uint64_t) qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL))
#define UNUSED(x) x

typedef struct Vortex {
    union { PCIDevice pci; ISADevice isa; } parent;
    NICState *nic; NICConf conf; MemoryRegion io, sysid; qemu_irq irq; void *chip; netcard_t card;
    uint32_t slot, iobase, irqn; char *media; bool eisa, fast, dead, cork, pnpoff, on;
    Pnp pnp; MemoryRegion asic; uint16_t eedata; int64_t eebusy;   /* 3C515: ISA bridge at I/O+2000h */
} Vortex;
static Vortex *cur;   /* the card whose model code is running now */

static int  device_get_config_int(const char *n) { return cur->slot; }
static int  device_get_config_mac(const char *n, int d) { return cur->conf.macaddr.a[3] << 16 | cur->conf.macaddr.a[4] << 8 | cur->conf.macaddr.a[5]; }
static void device_set_config_mac(const char *n, int m) { }
static uint8_t random_generate(void) { return 0; }
static void eisa_make_id(uint8_t *id, const char *v, uint16_t prod, int rev)
{
    id[0] = (v[0] - '@') << 2 | (v[1] - '@') >> 3; id[1] = (v[1] - '@') << 5 | (v[2] - '@'); id[2] = prod >> 8; id[3] = prod | rev;
}
static int  eisa_add(int s, uint8_t *id, void *r, void *w, void *rst, void *p) { return 1; }
static void eisa_set_wide(int s, void *a, void *b, void *c, void *d) { }
static void eisa_remove(int s) { }
static netcard_t *network_attach(void *p, uint8_t *mac, void *rx, void *ls) { return &cur->card; }
static void netcard_close(netcard_t *c) { }
static void network_tx(netcard_t *c, uint8_t *b, int n)
{
    if (!cur->dead) qemu_send_packet(qemu_get_queue(cur->nic), b, n);
}
/* the card must not be used with DMA: the driver has to work without bus mastering */
static void dma_bm_read(uint32_t a, uint8_t *b, uint32_t n, int s) { error_report("c59x: DMA"); abort(); }
static void dma_bm_write(uint32_t a, const uint8_t *b, uint32_t n, int s) { error_report("c59x: DMA"); abort(); }
static void vortex_irq(int on)
{
    if (cur->eisa) qemu_set_irq(cur->irq, on); else pci_set_irq(&cur->parent.pci, on);
}
#define picintlevel(m, st)   do { (void)(m); *(st) = 1; vortex_irq(1); } while (0)
#define picintclevel(m, st)  do { (void)(m); *(st) = 0; vortex_irq(0); } while (0)

#pragma GCC diagnostic ignored "-Wmissing-prototypes"
#include "model.inc"

/* ---- connectors: which ones the board has (ResetOptions) and which one the cable is in ---- */
static uint32_t cable(Vortex *v)   /* number of the connector with the cable */
{
    static const struct { const char *n; int x; } t[] = { {"tp", 0}, {"aui", 1}, {"bnc", 3}, {"tx", 4}, {"fx", 5}, {"none", 9} };
    for (int i = 0; v->media && i < ARRAY_SIZE(t); i++) if (!strcmp(v->media, t[i].n)) return t[i].x;
    return v->fast ? 4 : 0;
}
static void relink(Vortex *v)
{
    tc59x_t *d = v->chip; int x = (d->internal_config >> 20) & 7;
    d->link_up = cable(v) == x;
    v->dead = !d->link_up || (x == 3 && !(d->media_status & MEDIA_DC_CONVERTER));
}
static uint64_t vread(void *o, hwaddr a, unsigned n)
{
    Vortex *v = cur = o; uint16_t p = a;
    relink(v);
    if (v->cork && p >= 10 && p < 14 && !((tc59x_t *) v->chip)->window) return 0xffffffff;   /* the EEPROM is elsewhere */
    return n == 1 ? tc59x_read(p, v->chip) : n == 2 ? tc59x_readw(p, v->chip) : tc59x_readl(p, v->chip);
}
static void vwrite(void *o, hwaddr a, uint64_t x, unsigned n)
{
    Vortex *v = cur = o; uint16_t p = a; tc59x_t *d = v->chip; uint8_t c0 = d->tx_status_count;
    relink(v);
    if (v->cork && p == 14 && n == 2 && !(x >> 11)) { error_report("3c515: GlobalReset would clear the PnP configuration"); abort(); }
    if (n == 1) tc59x_write(p, x, d); else if (n == 2) tc59x_writew(p, x, d); else tc59x_writel(p, x, d);
    relink(v);
    /* on a connector without a cable sending ends with 16 collisions (BNC) or no carrier (AUI) */
    if (v->dead && d->tx_status_count > c0) {
        if (((d->internal_config >> 20) & 7) == 1) { if (d->stats_enabled) d->carrier_lost++; }
        else d->tx_status[d->tx_status_count - 1] |= TXS_MAX_COLLISIONS;
    }
    if (p == 14 && n == 2) qemu_flush_queued_packets(qemu_get_queue(v->nic));   /* frames that were waiting for room in the FIFO */
}
static const MemoryRegionOps vops = { .read = vread, .write = vwrite, .endianness = DEVICE_LITTLE_ENDIAN, .impl = { .min_access_size = 1, .max_access_size = 4 } };
static bool vcan(NetClientState *nc) { Vortex *v = qemu_get_nic_opaque(nc); tc59x_t *d = v->chip; return d->rx_count < RX_QUEUE && d->rx_used + 1522 < d->rx_size; }
static ssize_t vrx(NetClientState *nc, const uint8_t *b, size_t n)
{
    Vortex *v = cur = qemu_get_nic_opaque(nc); uint8_t t[2048];
    relink(v);
    if (v->dead || n > NET_MAX_FRAME) return n;
    memcpy(t, b, n); tc59x_rx(v->chip, t, n); return n;
}
static NetClientInfo vinfo = { .type = NET_CLIENT_DRIVER_NIC, .size = sizeof(NICState), .can_receive = vcan, .receive = vrx };

static void vcommon(Vortex *v, DeviceState *ds)
{
    device_t info = { .local = v->fast ? BOARD_3C597 : BOARD_3C592 };
    cur = v; qemu_macaddr_default_if_unset(&v->conf.macaddr);
    v->conf.macaddr.a[0] = 0; v->conf.macaddr.a[1] = 0x20; v->conf.macaddr.a[2] = 0xaf;
    if (!v->slot) v->slot = 2;
    v->chip = tc59x_init(&info);
    v->nic = qemu_new_nic(&vinfo, &v->conf, object_get_typename(OBJECT(ds)), ds->id, &ds->mem_reentrancy_guard, v);
    qemu_format_nic_info_str(qemu_get_queue(v->nic), v->conf.macaddr.a);
}
static const Property vprops[] = {
    DEFINE_NIC_PROPERTIES(Vortex, conf), DEFINE_PROP_UINT32("slot", Vortex, slot, 2), DEFINE_PROP_STRING("media", Vortex, media),
    DEFINE_PROP_UINT32("iobase", Vortex, iobase, 0x300), DEFINE_PROP_UINT32("irq", Vortex, irqn, 10), DEFINE_PROP_BOOL("nopnp", Vortex, pnpoff, false),
};
static void pci_realize(PCIDevice *p, Error **e)
{
    Vortex *v = (Vortex *) p; tc59x_t *d;
    v->fast = PCI_DEVICE_GET_CLASS(p)->device_id != 0x5900;
    p->config[PCI_INTERRUPT_PIN] = 1;
    vcommon(v, DEVICE(p)); d = v->chip;
    d->card_enable = 1; d->irq = 1; d->eeprom[3] = PCI_DEVICE_GET_CLASS(p)->device_id;
    memory_region_init_io(&v->io, OBJECT(v), &vops, v, "c59x", 32);
    pci_register_bar(p, 0, PCI_BASE_ADDRESS_SPACE_IO, &v->io);
}
static void vreset(DeviceState *ds) { Vortex *v = cur = (Vortex *) ds; tc59x_reset(v->chip); if (!v->eisa || v->cork) { ((tc59x_t *) v->chip)->card_enable = 1; ((tc59x_t *) v->chip)->irq = 1; } }

/* EISA: slot n takes ports n000h-nFFFh, the board answers at 0C80h */
static uint64_t sysread(void *o, hwaddr a, unsigned n) { static const uint8_t id[4] = { 0x49, 0x29, 0x04, 0x01 }; return id[a & 3]; }
static void syswrite(void *o, hwaddr a, uint64_t x, unsigned n) { }
static const MemoryRegionOps sysops = { .read = sysread, .write = syswrite, .impl = { .min_access_size = 1, .max_access_size = 1 } };
static void eisa_realize(DeviceState *ds, Error **e)
{
    Vortex *v = (Vortex *) ds; ISADevice *i = ISA_DEVICE(ds);
    v->eisa = true; v->fast = !strcmp(object_get_typename(OBJECT(ds)), "3c597"); vcommon(v, ds);
    ((tc59x_t *) v->chip)->resource_config = 0xa000; ((tc59x_t *) v->chip)->eeprom[9] = 0xa000;   /* IRQ 10 */
    v->irq = isa_get_irq(i, 10);
    memory_region_init_io(&v->io, OBJECT(v), &vops, v, "c59x-eisa", 0xd00); isa_register_ioport(i, &v->io, v->slot << 12);
    memory_region_init_io(&v->sysid, OBJECT(v), &sysops, v, "eisa-sysid", 4); isa_register_ioport(i, &v->sysid, 0xc80);
}
/* 3C515: windows as in the 3C595, configuration and EEPROM in the ISA bridge */
static uint64_t aread(void *o, hwaddr a, unsigned n)
{
    Vortex *v = o; bool busy = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) < v->eebusy;
    switch (a) {
    case 0: return 0x0805;   /* DMA 5 */
    case 2: return (v->iobase & 0x1f0) | v->irqn;
    case 10: return busy ? 0x200 : 0;
    case 12: return busy ? 0xffff : v->eedata;
    }
    return 0;
}
static void awrite(void *o, hwaddr a, uint64_t x, unsigned n)
{
    Vortex *v = o;
    if (a != 10) return;
    if ((x & 0xc0) != 0x80) { error_report("3c515: zapis do EEPROM"); abort(); }
    v->eedata = ((tc59x_t *) v->chip)->eeprom[x & 63]; v->eebusy = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + 162000;
}
static const MemoryRegionOps aops = { .read = aread, .write = awrite, .endianness = DEVICE_LITTLE_ENDIAN, .impl = { .min_access_size = 2, .max_access_size = 2 } };
static void cork_activate(void *o, bool on, uint16_t base, uint8_t irq)
{
    Vortex *v = cur = o; MemoryRegion *io = isa_address_space_io(&v->parent.isa);
    if (v->on) { qemu_irq_lower(v->irq); memory_region_del_subregion(io, &v->io); memory_region_del_subregion(io, &v->asic); v->on = false; }
    if (!on) return;
    v->iobase = base; v->irqn = irq; v->irq = isa_get_irq(&v->parent.isa, irq); v->on = true;
    memory_region_add_subregion(io, base, &v->io); memory_region_add_subregion(io, base + 0x2000, &v->asic);
}
static void cork_realize(DeviceState *ds, Error **e)
{
    Vortex *v = (Vortex *) ds; tc59x_t *d; static const uint8_t id[4] = { 0x50, 0x6d, 0x50, 0x51 };
    v->eisa = v->cork = v->fast = true; vcommon(v, ds); d = v->chip;
    d->eeprom[3] = 0x5051; d->eeprom[16] = 0x11c7; d->eeprom[10] = d->eeprom[11] = d->eeprom[12] = 0xffff; d->card_enable = 1; d->irq = 1;
    memory_region_init_io(&v->io, OBJECT(v), &vops, v, "3c515", 32); memory_region_init_io(&v->asic, OBJECT(v), &aops, v, "3c515-asic", 16);
    v->pnp.o = v; v->pnp.activate = cork_activate; v->irq = isa_get_irq(&v->parent.isa, v->irqn);
    if (v->pnpoff) cork_activate(v, true, v->iobase, v->irqn); else pnp_init(&v->pnp, ISA_DEVICE(ds), id, 0x100, 0x3e0, 0x20, 0x20, 0x9eb8);
}
static void pci_class(ObjectClass *k, const void *id)
{
    PCIDeviceClass *p = PCI_DEVICE_CLASS(k); DeviceClass *d = DEVICE_CLASS(k);
    p->realize = pci_realize; p->vendor_id = 0x10b7; p->device_id = (uintptr_t) id; p->class_id = PCI_CLASS_NETWORK_ETHERNET;
    device_class_set_props(d, vprops); device_class_set_legacy_reset(d, vreset); set_bit(DEVICE_CATEGORY_NETWORK, d->categories);
}
static void eisa_class(ObjectClass *k, const void *id)
{
    DeviceClass *d = DEVICE_CLASS(k);
    d->realize = id ? cork_realize : eisa_realize; device_class_set_props(d, vprops); device_class_set_legacy_reset(d, vreset); set_bit(DEVICE_CATEGORY_NETWORK, d->categories);
}
#define PCIT(n, i) { .name = n, .parent = TYPE_PCI_DEVICE, .instance_size = sizeof(Vortex), .class_init = pci_class, .class_data = (void *) i, \
    .interfaces = (const InterfaceInfo[]) { { INTERFACE_CONVENTIONAL_PCI_DEVICE }, { } } }
#define EISAT(n) { .name = n, .parent = TYPE_ISA_DEVICE, .instance_size = sizeof(Vortex), .class_init = eisa_class }
static const TypeInfo vtypes[] = { PCIT("3c590", 0x5900), PCIT("3c595", 0x5950), EISAT("3c592"), EISAT("3c597"),
    { .name = "3c515", .parent = TYPE_ISA_DEVICE, .instance_size = sizeof(Vortex), .class_init = eisa_class, .class_data = (void *) 1 } };
DEFINE_TYPES(vtypes)
