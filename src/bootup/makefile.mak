# BOOTUP.EXE: loads and starts the next program
# psymake runs in the output folder, build\bootup (tools/psymake.sh starts it there); the tools' paths are in config\SN.INI.
# One command for each rule: psymake can cut the end off the last of two.

CC   = ccpsx

SRC=..\..\bootup
CCOPTIONS = -O2 -G8 -c
OBJS      = boot.obj

bootup.exe: bootup.cpe
	cpe2x /CA bootup.cpe

bootup.cpe: $(OBJS)
	$(CC) -Xo$80014000 $(OBJS) -obootup.cpe,bootup.sym,bootup.map

boot.obj: $(SRC)\boot.c
	$(CC) $(CCOPTIONS) $(SRC)\boot.c -oboot.obj
