DRIVERS := C90XPKT C59XPKT E100P E1000P
TESTPROGS := build/SCRDUMP.COM build/PNPOFF.COM build/BMOFF.COM build/EISASIG.COM build/IRQ9.COM build/GFX.COM
PROGS := $(DRIVERS:%=build/%.COM) build/NETDET.COM build/DRVFIX.COM build/PUPPET.COM
all: $(PROGS) build/puppet.img $(TESTPROGS)
COMMON := src/pkt/core.inc src/pkt/load.inc src/pkt/pci.inc src/pkt/mii.inc src/pkt/util.inc
EL3 := src/pkt/el3.inc src/pkt/el3init.inc
build/C90XPKT.COM: src/pkt/c90x.asm $(COMMON) $(EL3)
build/C59XPKT.COM: src/pkt/c59x.asm src/pkt/eisa.inc $(COMMON) $(EL3)
build/E100P.COM: src/pkt/e100.asm $(COMMON)
build/E1000P.COM: src/pkt/e1000.asm $(COMMON)
build/NETDET.COM: src/pkt/netdet.asm src/pkt/nicdb.inc src/pkt/oldisa.inc src/pkt/eisa.inc src/pkt/pci.inc src/pkt/util.inc
build/DRVFIX.COM: src/pkt/drvfix.asm
build/PUPPET.COM: src/remote/puppet.asm src/remote/pinit.inc
build/%.COM:
	@mkdir -p build
	nasm -f bin -w-reloc -I src/pkt/ -I src/remote/ -l build/$*.lst -o $@ $<
build/SCRDUMP.COM: tests/scrdump.asm
build/PNPOFF.COM: tests/pnpoff.asm
build/BMOFF.COM: tests/bmoff.asm
build/EISASIG.COM: tests/eisasig.asm
build/IRQ9.COM: tests/irq9.asm
build/GFX.COM: tests/gfx.asm
clean:
	rm -rf build
.PHONY: all clean

PARTS := $(shell find disk vendor -type f ! -name '.*' ! -path '*/doc/*' ! -name '*.md' ! -name '*&*') tools/mkimage.py
build/puppet.img: $(PROGS) $(PARTS)
	python3 tools/mkimage.py
