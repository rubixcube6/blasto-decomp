# SCUS_944.12: the program the console starts; it loads FRONTEND
# psymake runs in the output folder, build\scus (tools/psymake.sh starts it there); the tools' paths are in config\SN.INI.
# One command for each rule: psymake can cut the end off the last of two.

CC   = ccpsx

SRC=..\..\scus
CCOPTIONS = -O2 -G8 -c
OBJS      = boot.obj

scus.exe: scus.cpe
	cpe2x /CA scus.cpe

scus.cpe: $(OBJS)
	$(CC) -Xo$80014000 $(OBJS) -oscus.cpe,scus.sym,scus.map

boot.obj: $(SRC)\boot.c
	$(CC) $(CCOPTIONS) $(SRC)\boot.c -oboot.obj
