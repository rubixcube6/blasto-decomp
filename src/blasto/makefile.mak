# BLASTO.EXE, the game, and BABES.EXE, the same game built with BABES defined in main.c: "psymake blasto", "psymake babes" or both
# psymake runs in the output folder, build\blasto (tools/psymake.sh starts it there); the tools' paths are in config\SN.INI.
# One command for each rule: psymake can cut the end off the last of two.

CC   = ccpsx
ASM  = asmpsx

SRC=..\..\blasto
ENGINE=..\..\engine
BABES=..\babes
HEADERS=..\..\blasto\blasto.h ..\..\engine\engine.h
CCOPTIONS  = -O2 -c
ASMOPTIONS = /l /o c+
LINKOPTS   = -Xo$80034800 -Xn500

# everything but main.obj, which the two programs compile differently
OBJS       = model_cleanup.obj draw.obj entity.obj screen.obj player.obj models.obj cd.obj cd2.obj \
            levgrid.obj script_entity.obj pad.obj pathkern.obj bground.obj drawblf.obj blf_emit.obj \
            blf_emit_gt3.obj blf_floor.obj script_operators.obj audio.obj sound.obj anims.obj \
            cosine.obj global_pointer.obj mesh.obj level_faces.obj sky.obj tagged_faces.obj \
            emitter.obj solid_model.obj vector.obj hud.obj weapons.obj sound_gp.obj xa.obj \
            spoken_lines.obj lfs.obj dialog.obj heap.obj exec.obj shutdown.obj card_file.obj \
            menu.obj text.obj sjis.obj game_frame.obj save_game.obj pad_remap.obj scratchpad.obj

all: blasto babes
	echo Done.

blasto: blasto.exe
	echo BLASTO done.

babes: $(BABES)\babes.exe
	echo BABES done.

blasto.exe: blasto.cpe
	cpe2x blasto.cpe

babes.exe: babes.cpe
	cpe2x /CA babes.cpe

# cpe2x cuts a name at its first point, so babes.exe is made here and copied
$(BABES)\babes.exe: babes.exe
	copy babes.exe $(BABES)

# blasto.lnk: the objects behind main.obj in link order, and the start-up code; -Xn500: room for the sound library's modules
blasto.cpe: main.obj $(OBJS) $(SRC)\blasto.lnk
	$(CC) $(LINKOPTS) main.obj @$(SRC)\blasto.lnk -oblasto.cpe,blasto.sym,blasto.map

babes.cpe: $(BABES)\main.obj $(OBJS) $(SRC)\blasto.lnk
	$(CC) $(LINKOPTS) $(BABES)\main.obj @$(SRC)\blasto.lnk -obabes.cpe,$(BABES)\babes.sym,$(BABES)\babes.map

main.obj: $(SRC)\main.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\main.c -omain.obj

$(BABES)\main.obj: $(SRC)\main.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) -DBABES $(SRC)\main.c -o$(BABES)\main.obj

model_cleanup.obj: $(SRC)\model_cleanup.c $(HEADERS) $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(SRC)\model_cleanup.c -omodel_cleanup.obj

draw.obj: $(ENGINE)\draw.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\draw.c -odraw.obj

entity.obj: $(SRC)\entity.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\entity.c -oentity.obj

screen.obj: $(ENGINE)\screen.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\screen.c -oscreen.obj

player.obj: $(SRC)\player.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\player.c -oplayer.obj

models.obj: $(SRC)\models.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h $(ENGINE)\gte.h
	$(CC) $(CCOPTIONS) $(SRC)\models.c -omodels.obj

cd.obj: $(ENGINE)\cd.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\cd.c -ocd.obj

cd2.obj: $(SRC)\cd2.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\cd2.c -ocd2.obj

levgrid.obj: $(SRC)\levgrid.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\levgrid.c -olevgrid.obj

script_entity.obj: $(SRC)\script_entity.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\script_entity.c -oscript_entity.obj

pad.obj: $(SRC)\pad.c $(HEADERS) $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(SRC)\pad.c -opad.obj

pathkern.obj: $(SRC)\pathkern.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h $(SRC)\script_natives.h
	$(CC) $(CCOPTIONS) $(SRC)\pathkern.c -opathkern.obj

bground.obj: $(SRC)\bground.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\bground.c -obground.obj

drawblf.obj: $(SRC)\drawblf.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\drawblf.c -odrawblf.obj

blf_emit.obj: $(SRC)\blf_emit.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\blf_emit.c -oblf_emit.obj

blf_emit_gt3.obj: $(SRC)\blf_emit_gt3.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\blf_emit_gt3.c -oblf_emit_gt3.obj

blf_floor.obj: $(SRC)\blf_floor.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\blf_floor.c -oblf_floor.obj

script_operators.obj: $(SRC)\script_operators.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\script_operators.c -oscript_operators.obj

audio.obj: $(ENGINE)\audio.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\audio.c -oaudio.obj

sound.obj: $(ENGINE)\sound.c $(ENGINE)\gpvm.h $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\sound.c -osound.obj

anims.obj: $(SRC)\anims.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\anims.c -oanims.obj

cosine.obj: $(ENGINE)\cosine.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\cosine.c -ocosine.obj

global_pointer.obj: $(ENGINE)\global_pointer.c
	$(CC) $(CCOPTIONS) $(ENGINE)\global_pointer.c -oglobal_pointer.obj

mesh.obj: $(SRC)\mesh.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h $(SRC)\tuned\mesh_emit_g3.h $(SRC)\tuned\mesh_emit_gt3.h $(SRC)\tuned\draw_env_mapped.h $(SRC)\blf_emit.h $(SRC)\tuned\blf_emit_g3_far.h
	$(CC) $(CCOPTIONS) $(SRC)\mesh.c -omesh.obj

level_faces.obj: $(SRC)\level_faces.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(SRC)\blf_emit.h $(SRC)\tuned\blf_emit_gt3_far.h $(SRC)\tuned\blf_emit_g3_near.h $(SRC)\tuned\blf_emit_gt3_near.h
	$(CC) $(CCOPTIONS) $(SRC)\level_faces.c -olevel_faces.obj

sky.obj: $(SRC)\sky.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(SRC)\tuned\sky_dome_emit.h
	$(CC) $(CCOPTIONS) $(SRC)\sky.c -osky.obj

tagged_faces.obj: $(SRC)\tagged_faces.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h $(SRC)\script_natives.h
	$(CC) $(CCOPTIONS) $(SRC)\tagged_faces.c -otagged_faces.obj

emitter.obj: $(ENGINE)\emitter.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\emitter.c -oemitter.obj

solid_model.obj: $(SRC)\solid_model.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\solid_model.c -osolid_model.obj

vector.obj: $(ENGINE)\vector.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\vector.c -ovector.obj

hud.obj: $(ENGINE)\hud.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h $(ENGINE)\gte.h
	$(CC) $(CCOPTIONS) $(ENGINE)\hud.c -ohud.obj

weapons.obj: $(SRC)\weapons.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gte.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\weapons.c -oweapons.obj

sound_gp.obj: $(ENGINE)\sound_gp.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\sound_gp.c -osound_gp.obj

xa.obj: $(ENGINE)\xa.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\xa.c -oxa.obj

spoken_lines.obj: $(SRC)\spoken_lines.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\spoken_lines.c -ospoken_lines.obj

lfs.obj: $(ENGINE)\lfs.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\lfs.c -olfs.obj

dialog.obj: $(SRC)\dialog.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\dialog.c -odialog.obj

heap.obj: $(ENGINE)\heap.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\heap.c -oheap.obj

exec.obj: $(ENGINE)\exec.c
	$(CC) $(CCOPTIONS) $(ENGINE)\exec.c -oexec.obj

shutdown.obj: $(ENGINE)\shutdown.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\shutdown.c -oshutdown.obj

card_file.obj: $(ENGINE)\card_file.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(ENGINE)\card_file.c -ocard_file.obj

menu.obj: $(SRC)\menu.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\menu.c -omenu.obj

text.obj: $(SRC)\text.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\text.c -otext.obj

sjis.obj: $(ENGINE)\sjis.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(ENGINE)\sjis.c -osjis.obj

game_frame.obj: $(SRC)\game_frame.c $(HEADERS) $(ENGINE)\scratchpad.h $(ENGINE)\gpvm.h
	$(CC) $(CCOPTIONS) $(SRC)\game_frame.c -ogame_frame.obj

save_game.obj: $(SRC)\save_game.c $(HEADERS) $(ENGINE)\scratchpad.h
	$(CC) $(CCOPTIONS) $(SRC)\save_game.c -osave_game.obj

pad_remap.obj: $(ENGINE)\pad_remap.c $(ENGINE)\engine.h $(ENGINE)\scratchpad.h $(ENGINE)\tuned\memory_fill.h
	$(CC) $(CCOPTIONS) $(ENGINE)\pad_remap.c -opad_remap.obj

scratchpad.obj: $(SRC)\scratchpad.asm
	$(ASM) $(ASMOPTIONS) $(SRC)\scratchpad.asm,scratchpad.obj
