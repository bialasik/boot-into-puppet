/* Minimal ISA Plug and Play card for the test models (one per machine), following specification 1.0a. */
typedef struct Pnp {
    MemoryRegion addr, data, rd; MemoryRegion *io; uint8_t res[128]; int len, ptr, bit, idx, key; uint8_t lfsr, reg, csn, st, cfg[256];
    bool flip, mapped; void (*activate)(void *o, bool on, uint16_t base, uint8_t irq); void *o;
} Pnp;
enum { PNP_KEY, PNP_SLEEP, PNP_ISO, PNP_CONFIG };
static uint8_t pnp_next(uint8_t l) { return l >> 1 | (((l ^ l >> 1) & 1) << 7); }
static void pnp_apply(Pnp *p) { p->activate(p->o, p->cfg[0x30] & 1, p->cfg[0x60] << 8 | p->cfg[0x61], p->cfg[0x70] & 15); }
static void pnp_waddr(void *o, hwaddr a, uint64_t v, unsigned n)
{
    Pnp *p = o;
    if (p->st != PNP_KEY) { p->reg = v; p->bit = p->reg == 1 ? p->bit : p->bit; return; }
    if (v == p->lfsr) { p->lfsr = pnp_next(p->lfsr); if (++p->key == 32) { p->st = PNP_SLEEP; p->key = 0; p->lfsr = 0x6a; } }
    else { p->key = 0; p->lfsr = 0x6a; }
}
static void pnp_wdata(void *o, hwaddr a, uint64_t v, unsigned n)
{
    Pnp *p = o;
    if (p->st == PNP_KEY) return;
    switch (p->reg) {
    case 0: if (p->st == PNP_ISO) { memory_region_set_address(&p->rd, v << 2 | 3); memory_region_set_enabled(&p->rd, true); } return;
    case 2: if (v & 1) { memset(p->cfg, 0, sizeof(p->cfg)); pnp_apply(p); } if (v & 4) p->csn = 0; if (v & 2) { p->st = PNP_KEY; p->key = 0; p->lfsr = 0x6a; } return;
    case 3: p->ptr = p->bit = 0; p->flip = false; p->st = v != p->csn ? PNP_SLEEP : v ? PNP_CONFIG : PNP_ISO; return;
    case 6: if (p->st == PNP_ISO || p->st == PNP_CONFIG) { p->csn = v; p->st = PNP_CONFIG; } return;
    }
    if (p->st != PNP_CONFIG || p->cfg[7]) { if (p->st == PNP_CONFIG && p->reg == 7) p->cfg[7] = v; return; }
    p->cfg[p->reg] = v;
    if (p->reg == 0x30) pnp_apply(p);
}
static uint64_t pnp_read(void *o, hwaddr a, unsigned n)
{
    Pnp *p = o; uint8_t v;
    if (p->st == PNP_ISO && p->reg == 1 && p->bit < 72) {
        v = p->res[p->bit >> 3] >> (p->bit & 7) & 1 ? (p->flip ? 0xaa : 0x55) : 0xff;
        if (p->flip) p->bit++;
        p->flip = !p->flip; return v;
    }
    if (p->st != PNP_CONFIG) return 0xff;
    switch (p->reg) {
    case 4: return p->ptr < p->len ? p->res[p->ptr++] : 0xff;
    case 5: return 1;
    case 6: return p->csn;
    }
    return p->cfg[7] && p->reg != 7 ? 0xff : p->cfg[p->reg];
}
static const MemoryRegionOps pnp_aops = { .read = NULL, .write = pnp_waddr, .impl = { .max_access_size = 1 } };
static const MemoryRegionOps pnp_dops = { .write = pnp_wdata, .impl = { .max_access_size = 1 } };
static const MemoryRegionOps pnp_rops = { .read = pnp_read, .impl = { .max_access_size = 1 } };
/* id: 4 bytes of the compressed identifier; port range and IRQ mask as in the card resource description */
static void pnp_init(Pnp *p, ISADevice *d, const uint8_t *id, uint16_t lo, uint16_t hi, uint8_t step, uint8_t len, uint16_t irqs)
{
    uint8_t c = 0x6a; int i, b;
    const uint8_t r[] = { 0x0a, 0x10, 0x10, 0x82, 4, 0, 'T', 'e', 's', 't', 0x15, id[0], id[1], id[2], id[3], 0,
        0x47, 1, lo, lo >> 8, hi, hi >> 8, step, len, 0x22, irqs, irqs >> 8, 0x79, 0 };
    memcpy(p->res, id, 4); p->res[4] = 0x12; p->res[5] = 0x34; p->res[6] = 0x56; p->res[7] = 0x78;
    for (i = 0; i < 8; i++) for (b = 0; b < 8; b++) c = c >> 1 | (((c ^ c >> 1) & 1) ^ (p->res[i] >> b & 1)) << 7;
    p->res[8] = c; memcpy(p->res + 9, r, sizeof(r)); p->len = 9 + sizeof(r); p->lfsr = 0x6a;
    p->io = isa_address_space_io(d);
    memory_region_init_io(&p->addr, OBJECT(d), &pnp_aops, p, "pnp-addr", 1); memory_region_add_subregion_overlap(p->io, 0x279, &p->addr, 1);
    memory_region_init_io(&p->data, OBJECT(d), &pnp_dops, p, "pnp-data", 1); memory_region_add_subregion_overlap(p->io, 0xa79, &p->data, 1);
    memory_region_init_io(&p->rd, OBJECT(d), &pnp_rops, p, "pnp-read", 1); memory_region_add_subregion_overlap(p->io, 0x203, &p->rd, 1);
    memory_region_set_enabled(&p->rd, false);
}
