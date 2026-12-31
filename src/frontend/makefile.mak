# FRONTEND.EXE: the title, the menus, the memory card screens and the movies
# psymake runs in the output folder, build\frontend (tools/psymake.sh starts it there); the tools' paths are in config\SN.INI.
# One command for each rule: psymake can cut the end off the last of two.

CC   = ccpsx
ASM  = asmpsx

SRC=..\..\frontend
ENGINE=..\..\engine
HEADERS=..\..\frontend\frontend.h ..\..\engine\engine.h
CCOPTIONS  = -O2 -c
ASMOPTIONS = /l
OBJS       = frontend.obj heap.obj cardai.obj card_file.obj sjis.obj movie.obj movie_seek.obj \
            text.obj audio.obj sound.obj sound_gp.obj cd.obj xa.obj screen.obj pad.obj draw.obj \
            hud.obj exec.obj vector.obj cosine.obj emitter.obj lfs.obj shutdown.obj \
            global_pointer.obj pad_remap.obj scratchpad.obj

frontend.exe: frontend.cpe
	cpe2x /CA frontend.cpe

# frontend.lnk: the objects in link order; -Xn500: room for the sound library's modules
frontend.cpe: $(OBJS) $(SRC)\frontend.lnk
	$(CC) -Xo$80034800 -Xn500 @$(SRC)\frontend.lnk -ofrontend.cpe,frontend.sym,frontend.map

frontend.obj: $(SRC)\frontend.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\frontend.c -ofrontend.obj

heap.obj: $(ENGINE)\heap.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\heap.c -oheap.obj

cardai.obj: $(SRC)\cardai.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\cardai.c -ocardai.obj

card_file.obj: $(ENGINE)\card_file.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\card_file.c -ocard_file.obj

sjis.obj: $(ENGINE)\sjis.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\sjis.c -osjis.obj

movie.obj: $(SRC)\movie.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\movie.c -omovie.obj

movie_seek.obj: $(SRC)\movie_seek.c
	$(CC) $(CCOPTIONS) $(SRC)\movie_seek.c -omovie_seek.obj

text.obj: $(SRC)\text.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\text.c -otext.obj

audio.obj: $(ENGINE)\audio.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\audio.c -oaudio.obj

sound.obj: $(ENGINE)\sound.c $(ENGINE)\gpvm.h $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\sound.c -osound.obj

sound_gp.obj: $(ENGINE)\sound_gp.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\sound_gp.c -osound_gp.obj

cd.obj: $(ENGINE)\cd.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\cd.c -ocd.obj

xa.obj: $(ENGINE)\xa.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\xa.c -oxa.obj

screen.obj: $(ENGINE)\screen.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\screen.c -oscreen.obj

pad.obj: $(SRC)\pad.c $(HEADERS) $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(SRC)\pad.c -opad.obj

draw.obj: $(ENGINE)\draw.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\draw.c -odraw.obj

hud.obj: $(ENGINE)\hud.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h $(ENGINE)\gte.h
	$(CC) $(CCOPTIONS) $(ENGINE)\hud.c -ohud.obj

exec.obj: $(ENGINE)\exec.c
	$(CC) $(CCOPTIONS) $(ENGINE)\exec.c -oexec.obj

vector.obj: $(ENGINE)\vector.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\vector.c -ovector.obj

cosine.obj: $(ENGINE)\cosine.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\cosine.c -ocosine.obj

emitter.obj: $(ENGINE)\emitter.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\emitter.c -oemitter.obj

lfs.obj: $(ENGINE)\lfs.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\lfs.c -olfs.obj

shutdown.obj: $(ENGINE)\shutdown.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\shutdown.c -oshutdown.obj

global_pointer.obj: $(ENGINE)\global_pointer.c
	$(CC) $(CCOPTIONS) $(ENGINE)\global_pointer.c -oglobal_pointer.obj

pad_remap.obj: $(ENGINE)\pad_remap.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\tuned\memory_fill.h
	$(CC) $(CCOPTIONS) $(ENGINE)\pad_remap.c -opad_remap.obj

scratchpad.obj: $(SRC)\scratchpad.asm
	$(ASM) $(ASMOPTIONS) $(SRC)\scratchpad.asm,scratchpad.obj
