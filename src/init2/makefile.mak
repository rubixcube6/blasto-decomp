# INIT2.EXE: the memory card and dongle tool, after Sony's DONGLE sample
# psymake runs in the output folder, build\init2 (tools/psymake.sh starts it there); the tools' paths are in config\SN.INI.
# One command for each rule: psymake can cut the end off the last of two.

CC   = ccpsx
ASM  = asmpsx

SRC=..\..\init2
CCOPTIONS  = -O2 -G8 -c
ASMOPTIONS = /l
OBJS       = main.obj card.obj window.obj dongle.obj dongread.obj asc2sjis.obj loader.obj \
            datafile.obj

init2.exe: init2.cpe
	cpe2x /CA init2.cpe

# init2.lnk: the objects in link order (a DOS command line holds 126 characters)
init2.cpe: $(OBJS) $(SRC)\init2.lnk
	$(CC) -Xo$80034800 @$(SRC)\init2.lnk -oinit2.cpe,init2.sym,init2.map

main.obj: $(SRC)\main.c $(SRC)\card.h $(SRC)\dongle.h $(SRC)\window.h $(SRC)\dongread.h
	$(CC) $(CCOPTIONS) $(SRC)\main.c -omain.obj

card.obj: $(SRC)\card.c $(SRC)\card.h
	$(CC) $(CCOPTIONS) $(SRC)\card.c -ocard.obj

window.obj: $(SRC)\window.c $(SRC)\window.h
	$(CC) $(CCOPTIONS) $(SRC)\window.c -owindow.obj

dongle.obj: $(SRC)\dongle.c $(SRC)\card.h $(SRC)\dongle.h $(SRC)\asc2sjis.h
	$(CC) $(CCOPTIONS) $(SRC)\dongle.c -odongle.obj

dongread.obj: $(SRC)\dongread.c $(SRC)\dongread.h $(SRC)\dongle.h
	$(CC) $(CCOPTIONS) $(SRC)\dongread.c -odongread.obj

asc2sjis.obj: $(SRC)\asc2sjis.c $(SRC)\asc2sjis.h
	$(CC) $(CCOPTIONS) $(SRC)\asc2sjis.c -oasc2sjis.obj

loader.obj: $(SRC)\loader.c
	$(CC) $(CCOPTIONS) $(SRC)\loader.c -oloader.obj

# the menu's picture, dongle.tim, is taken in with incbin
datafile.obj: $(SRC)\datafile.asm dongle.tim
	$(ASM) $(ASMOPTIONS) $(SRC)\datafile.asm,datafile.obj
