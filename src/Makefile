# Blasto byte-exact recompilation: the Linux side of the build.
#
# Each program is built by PsyQ's own make, PSYMAKE, from the makefile in its source folder (bootup/makefile.mak, ...; BABES's
# stands in blasto/makefile.mak): CCPSX -> ASPSX / ASMPSX -> PSYLINK -> CPE2X, with the tools' paths in config/SN.INI.  A target
# here deletes the old objects, starts PSYMAKE (tools/psymake.sh, which builds everything, whatever the dates say) and compares
# the program with retail.  So a file that is missing from a makefile stops the link, instead of an object of an older build
# standing in for it.  The rest is the project's own: repack, image, verify-all.
# Nothing here checks the machine or the setup: run tools/setup.py once by hand (README.md); `python3 src/tools/setup.py --verify`
# (from the repository root) checks a machine.
# Requires: wine32 (Wine's 32-bit loader; tools/wine32.sh) and the files tools/setup.py installs from the user's own discs (PsyQ
# SDKs, MS-DOS Player, game files).

TOOLS    := tools
PSYMAKE  := $(TOOLS)/psymake.sh
BUILD    := build
# Untracked inputs, all provided by tools/setup.py.
RETAIL    := ../exe_staging
ASSETS    := ../exe_assets
EXTRACTED := ../extracted
DISC      := ../Blasto.bin
GAME      := ../Blasto Retail Game

.PHONY: all blasto blasto-and-babes bootup scus init2 babes frontend \
        repack image verify-all clean
all:

# --- BLASTO.EXE and BABES.EXE ---
# One makefile, blasto/makefile.mak: BABES links BLASTO's objects and has only main.obj for itself, in build/babes.  PSYMAKE makes
# babes.EXE in build/blasto and copies it.  blasto-and-babes compiles the shared files once for both; image and verify-all use it.
BLASTO_OLD := $(BUILD)/blasto/*.obj $(BUILD)/blasto/blasto.EXE
BABES_OLD  := $(BUILD)/babes/*.obj $(BUILD)/babes/babes.EXE $(BUILD)/blasto/babes.EXE
define check_blasto
	cp $(BUILD)/blasto/blasto.EXE $(BUILD)/blasto.bin
	@cmp $(BUILD)/blasto.bin $(RETAIL)/BLASTO.EXE && \
	  echo "BLASTO.EXE: byte-identical" || { echo "BLASTO.EXE: DIFFERS"; exit 1; }
endef
define check_babes
	cp $(BUILD)/babes/babes.EXE $(BUILD)/babes.bin
	@cmp $(BUILD)/babes.bin $(RETAIL)/BABES.EXE && \
	  echo "BABES.EXE: byte-identical" || { echo "BABES.EXE: DIFFERS"; exit 1; }
endef

blasto:
	rm -f $(BLASTO_OLD)
	$(PSYMAKE) blasto blasto
	$(check_blasto)

# keeps BLASTO's own main.obj: the tools read it beside BLASTO.EXE
babes:
	mkdir -p $(BUILD)/babes $(BUILD)/blasto
	rm -f $(filter-out $(BUILD)/blasto/main.obj,$(wildcard $(BUILD)/blasto/*.obj)) $(BABES_OLD)
	$(PSYMAKE) blasto babes
	$(check_babes)

blasto-and-babes:
	mkdir -p $(BUILD)/babes
	rm -f $(BLASTO_OLD) $(BABES_OLD)
	$(PSYMAKE) blasto all
	$(check_blasto)
	$(check_babes)

# --- BOOTUP.EXE ---
bootup:
	rm -f $(BUILD)/bootup/*.obj $(BUILD)/bootup/*.EXE
	$(PSYMAKE) bootup
	cp $(BUILD)/bootup/bootup.EXE $(BUILD)/bootup.bin
	@cmp $(BUILD)/bootup.bin $(RETAIL)/BOOTUP.EXE && \
	  echo "BOOTUP.EXE: byte-identical" || { echo "BOOTUP.EXE: DIFFERS"; exit 1; }

# --- SCUS_944.12 ---
scus:
	rm -f $(BUILD)/scus/*.obj $(BUILD)/scus/*.EXE
	$(PSYMAKE) scus
	cp $(BUILD)/scus/scus.EXE $(BUILD)/scus.bin
	@cmp $(BUILD)/scus.bin $(RETAIL)/SCUS_944.12 && \
	  echo "SCUS_944.12: byte-identical" || { echo "SCUS_944.12: DIFFERS"; exit 1; }

# --- INIT2.EXE ---
# datafile.asm takes in Sony's picture, dongle.tim.  It is not tracked: tools/setup.py cuts it from the user's own disc.
init2:
	mkdir -p $(BUILD)/init2
	rm -f $(BUILD)/init2/*.obj $(BUILD)/init2/*.EXE
	cp $(ASSETS)/init2/dongle.tim $(BUILD)/init2/dongle.tim
	$(PSYMAKE) init2
	cp $(BUILD)/init2/init2.EXE $(BUILD)/init2.bin
	@cmp $(BUILD)/init2.bin $(RETAIL)/INIT2.EXE && \
	  echo "INIT2.EXE: byte-identical" || { echo "INIT2.EXE: DIFFERS"; exit 1; }

# --- FRONTEND.EXE ---
frontend:
	rm -f $(BUILD)/frontend/*.obj $(BUILD)/frontend/*.EXE
	$(PSYMAKE) frontend
	cp $(BUILD)/frontend/frontend.EXE $(BUILD)/frontend.bin
	@cmp $(BUILD)/frontend.bin $(RETAIL)/FRONTEND.EXE && \
	  echo "FRONTEND.EXE: byte-identical" || { echo "FRONTEND.EXE: DIFFERS"; exit 1; }

# --- DAT/LFS repack + disc image — byte-compare vs retail ---
repack:
	python3 $(TOOLS)/repack_dat.py $(EXTRACTED) repack/dat_manifest.json $(BUILD)/repack
	@cmp $(BUILD)/repack/BLASTO.DAT "$(GAME)/BLASTO.DAT" && \
	  cmp $(BUILD)/repack/BLASTO.LFS "$(GAME)/BLASTO.LFS" && \
	  echo "DAT/LFS: byte-identical" || { echo "DAT/LFS: DIFFERS"; exit 1; }

image: blasto-and-babes bootup scus init2 frontend repack
	python3 $(TOOLS)/build_image.py "$(GAME)" $(BUILD) repack/image_layout.json $(BUILD)/rebuilt.bin
	@cmp $(BUILD)/rebuilt.bin $(DISC) && \
	  echo "rebuilt.bin: byte-identical" || { echo "rebuilt.bin: DIFFERS"; exit 1; }

verify-all: image
	@python3 $(TOOLS)/sdk_name_check.py
	@echo "verify-all: all six EXEs + DAT/LFS + disc image byte-identical"

clean:
	rm -rf $(BUILD)
