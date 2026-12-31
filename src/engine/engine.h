/* engine.h: what BLASTO, BABES and FRONTEND have in common: the types and constants of the files in this folder, what these files declare for others,
   and at the end the little they take from the files each program has for itself.  blasto.h and frontend.h include it.
   The scripts, the levels, the models and the entities are the game's: the front end runs none, and the functions their comments name are in blasto/. */
#ifndef ENGINE_H
#define ENGINE_H
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libgte.h>	/* MATRIX, SVECTOR, VECTOR, CVECTOR */
#include <libgpu.h>	/* TIM_IMAGE, DRAWENV, POLY_* */
#include "scratchpad.h"	/* scratchpad */

/* Some functions were tuned by hand.  1: as the game was shipped; 0: their C versions, which do the same. */
#ifndef TUNE
#define TUNE 1
#endif

/* ---- the scripts ---- */

/* What a script's native answers; 0 or less: go on at that place in the script, negated (gp_thread_run) */
#define GP_AGAIN 1	/* the script stops, and this instruction runs again in the next frame */
#define GP_NEXT 2	/* go on with the next instruction */
#define GP_WAIT 3	/* the script stops, and goes on with the next instruction in the next frame */
/* GpArgument.kind */
#define ARGUMENT_NUMBER 1
#define ARGUMENT_SHORT 2	/* a short variable, or (negative) a value on the stack */
#define ARGUMENT_INT 3	/* the same with an int */
#define ARGUMENT_PLACE 4	/* in the script, counted from here */
#define ARGUMENT_NAME 5	/* 8 characters */
#define ARGUMENT_NUMBER_2 6	/* taken as ARGUMENT_NUMBER */
#define ARGUMENT_TEXT 7	/* 16 characters */
#define ARGUMENT_COMMON_PLACE 8	/* in the common section */
/* One argument of a script call as the engine leaves it in the scratchpad (argument n at word 7 * n): its kind (ARGUMENT_NUMBER ...), the address of the
   variable it came from (a native writes results back through it) and its value. */
typedef struct {
	int kind;
	void *address;
	int value;
	union {
		char text[16];	/* a text argument's characters */
		int words[4];	/* the same, as the engine writes them */
	} tail;
} GpArgument;

#define gp_arguments ((GpArgument *)&scratchpad)
/* argument i, for a loop (needs <libetc.h>) */
#define gp_argument(i) (((GpArgument *)getScratchAddr(0))[i].value)
#define gp_argument_kind(i) (((GpArgument *)getScratchAddr(0))[i].kind)
#define gp_argument_address(i) (((GpArgument *)getScratchAddr(0))[i].address)
#define gp_argument_text(i) (((GpArgument *)getScratchAddr(0))[i].tail.text)
#define gp_argument_words(i) (((GpArgument *)getScratchAddr(0))[i].tail.words)
/* The variable an argument came from takes a result: a short or an int, by the argument's kind. */
#define gp_result_store(n, result) \
    if (gp_argument_kind(n) == ARGUMENT_SHORT) \
        *(short *)gp_argument_address(n) = result; \
    else \
        *(int *)gp_argument_address(n) = result;
/* The values of the first ten arguments. */
#define gp_arg0 (((int *)&scratchpad)[2])
#define gp_arg1 (((int *)&scratchpad)[9])
#define gp_arg2 (((int *)&scratchpad)[16])
#define gp_arg3 (((int *)&scratchpad)[23])
#define gp_arg4 (((int *)&scratchpad)[30])
#define gp_arg5 (((int *)&scratchpad)[37])
#define gp_arg6 (((int *)&scratchpad)[44])
#define gp_arg7 (((int *)&scratchpad)[51])
#define gp_arg8 (((int *)&scratchpad)[58])
#define gp_arg9 (((int *)&scratchpad)[65])

struct PlayerEntity;
struct LevelNode;
struct GameState;
struct GpThread;
struct EventBinding;

/* The head of every record a script can drive: an entity, a group of tagged faces, a level, the game's state, a script
   object.  gp_self_pointer points 16 bytes into it, just behind these. */
typedef struct ScriptOwner {
	struct GpThread *threads;	/* its threads, the newest first */
	struct EventBinding *bindings;	/* what it does on which event */
	char pad_08[4];
	struct CallFrame *call_frames;	/* the arguments of the calls made to it */
	unsigned char pad_10[3];
	unsigned char request_serial;	/* of the read of its model that runs (object_load_in_background); 0: none */
} ScriptOwner;

/* A script file (gp_module_register). */
typedef struct ScriptModule {
	struct ScriptModule *next, *previous;
	struct ScriptSection *sections;
	struct ScriptSection *common;	/* the section named COMMON, always loaded */
	int users;			/* threads and bindings that run its code */
	char name[16];
	struct OpenFile *file;
} ScriptModule;

/* What a section offers by name (gp_export_find_typed): 20 bytes, the list ends at an empty name. */
typedef struct ScriptExport {
	char name[8];
	char kind[8];		/* "OBJ", "LEVEL", "TAGGED", ... */
	u_short position;	/* where its code starts, in words */
	char pad_12[2];
} ScriptExport;

/* A section of a script file: its code is loaded when it is needed (gp_section_load). */
typedef struct ScriptSection {
	struct ScriptSection *next, *previous;
	struct ScriptModule *module;
	int users;
	char name[8];
	int export_count;
	struct ScriptExport *exports;
	int *code;
	int file_offset, file_size;	/* where it is in the file */
	int exports_size;		/* the code starts behind the exports */
	int code_size;
	int buffer_start;	/* where it begins in the read buffer: a read starts at a sector */
	unsigned char pad_38[12];
	unsigned loaded : 1;
	unsigned loading : 1;
	unsigned goes : 1;	/* when nothing uses it any more */
} ScriptSection;

/* Eight entries of a thread's stack; a full one gets another in front of it (gp_stack_push). */
typedef struct StackSegment {
	struct StackSegment *next, *previous;
	int count;
	int values[8];
	void *addresses[8];	/* of the variables the values came from; 0: the value stands alone */
} StackSegment;

/* A running script thread (76 bytes; the running one is gp_thread, gpvm.h); a script call leaves its result in it. */
typedef struct GpThread {
	struct GpThread *next, *previous;	/* all threads */
	struct GpThread *older, *newer;		/* the owner's threads, or the children of one parent */
	struct GpThread *parent, *children;
	struct EventBinding *bindings;		/* the bindings that end with it */
	StackSegment *return_stack;
	StackSegment *stack;		/* arguments and local variables */
	ScriptSection *section;
	int export_index;
	int position;		/* the next instruction, in words */
	short sleep_time;	/* frames, while it is asleep */
	short suspended;
	struct ScriptOwner *owner;
	char name[8];
	int result;
	struct ScriptOwner *other_owner;	/* not 0: the record it drives for now in place of its owner */
	int ended : 1;		/* it is freed in the next round */
	int woken : 1;
	int asleep : 1;
} GpThread;

extern u_char *gp_self_pointer;	/* what the running script drives, 16 bytes in (draw.c) */
/* The entity a script drives; the same for a level, a group of tagged faces and the others. */
#define driven_entity ((PlayerEntity *)(gp_self_pointer - 16))
#define driven_level ((LevelNode *)(gp_self_pointer - 16))
#define driven_faces ((TaggedFaces *)(gp_self_pointer - 16))
#define driven_model ((Model *)(gp_self_pointer - 16))
#define driven_object ((ScriptObject *)(gp_self_pointer - 16))
#define driven_owner ((ScriptOwner *)(gp_self_pointer - 16))

/* The place of a binding in the list of all of them. */
typedef struct BindingLink {
	struct BindingLink *next, *previous;
} BindingLink;

/* The code an owner runs on an event (gp_binding_allocate; 108 bytes).  Events from 65536 on reach every owner. */
typedef struct EventBinding {
	struct EventBinding *next, *previous;			/* the owner's */
	struct EventBinding *next_global, *previous_global;	/* those of the events that reach every owner */
	struct EventBinding *next_of_thread, *previous_of_thread;
	BindingLink all;
	unsigned char pad_20[8];
	GpThread *thread;	/* it ends with this thread; 0: with its owner */
	unsigned char pad_2C[16];
	ScriptSection *section;
	int export_index;
	int position;
	char pad_48[2];
	short suspended;
	struct ScriptOwner *owner;
	unsigned char pad_50[20];
	int event;
	unsigned stays : 1;	/* after the event */
	unsigned started : 1;	/* its thread was started suspended */
} EventBinding;

/* The arguments of a call to an owner, for its script to read (call_frame_push; 48 bytes). */
typedef struct CallFrame {
	struct CallFrame *next, *previous;
	struct ScriptOwner *caller;
	int event;
	int arguments[8];
} CallFrame;

/* An object without a model that scripts share by name (shared_object_take; 164 bytes). */
typedef struct ScriptObject {
	ScriptOwner scripts;
	struct ScriptObject *next, *previous;
	char name[8];
	int argument;
	struct PlayerEntity *users;	/* the entities that hold it */
	unsigned char pad_2C[48];
	struct GameState *game;
	unsigned char pad_60[64];
	short busy;	/* it is not freed yet: it gets EVENT_KILLED instead */
	char pad_A2[2];
} ScriptObject;

/* What a script is told (gp_event_post); 19, 28, 30 and 36 go to a few scripts only */
#define EVENT_CALLED 0	/* by another's script (call_frame_push) */
#define EVENT_LOADED 1	/* what it asked for is there */
#define EVENT_KILLED 2	/* or done with */
#define EVENT_HIT 5
#define EVENT_FLOOR 6	/* it stands on something (or met a ceiling), or something stands on it */
#define EVENT_WALL 7	/* it met something at its side, or something met it */
#define EVENT_TOUCHED 10
#define EVENT_SEES 11	/* 11 to 27: the senses */
#define EVENT_NEAR 12
#define EVENT_PLAYER_NEAR 13
#define EVENT_LEDGE 14
#define EVENT_TURNED 15
#define EVENT_AIMED 16
#define EVENT_LOOKED 17
#define EVENT_IN_WATER 18
#define EVENT_UNDER_WATER 19	/* the player, in every frame */
#define EVENT_SEES_NOT 20
#define EVENT_NOT_NEAR 21
#define EVENT_PLAYER_NOT_NEAR 22
#define EVENT_NO_LEDGE 23
#define EVENT_TURNS 24
#define EVENT_AIMS 25
#define EVENT_LOOKS 26
#define EVENT_OUT_OF_WATER 27
#define EVENT_AT_SURFACE 28	/* the player, in every frame, or out of the water */
#define EVENT_TOO_FAR 29	/* from the player and its home */
#define EVENT_DEFLECTED 30	/* a shot: by a player whom nothing hurts; the vehicle: the player dives */
#define EVENT_STRONG_SHOT 36	/* the player: a shot of an enemy that does 672 damage */
#define EVENT_VOICE 41	/* the player: a line begins (with 20) or is over (with 0) */
#define EVENT_GONE 43	/* it dies and does not come back */
/* the same for a level */
#define EVENT_LEVEL_ENTERED 2	/* the player stands on its ground now */
#define EVENT_LEVEL_LEFT 3	/* and no longer */
/* and what every record with a script is told: the first pad's buttons when they go down; when they go up it is EVENT_RELEASED more */
#define EVENT_FOR_ALL 0x10000
#define EVENT_BUTTON (EVENT_FOR_ALL | 2)	/* any button */
#define EVENT_DIRECTION (EVENT_FOR_ALL | 3)	/* any of the four */
#define EVENT_LEFT (EVENT_FOR_ALL | 6)
#define EVENT_RIGHT (EVENT_FOR_ALL | 7)
#define EVENT_UP (EVENT_FOR_ALL | 8)
#define EVENT_DOWN (EVENT_FOR_ALL | 9)
#define EVENT_SQUARE (EVENT_FOR_ALL | 10)
#define EVENT_TRIANGLE (EVENT_FOR_ALL | 11)
#define EVENT_CIRCLE (EVENT_FOR_ALL | 12)
#define EVENT_CROSS (EVENT_FOR_ALL | 13)
#define EVENT_SELECT (EVENT_FOR_ALL | 14)
#define EVENT_START (EVENT_FOR_ALL | 15)
#define EVENT_L1 (EVENT_FOR_ALL | 16)
#define EVENT_L2 (EVENT_FOR_ALL | 17)
#define EVENT_R1 (EVENT_FOR_ALL | 18)
#define EVENT_R2 (EVENT_FOR_ALL | 19)
#define EVENT_RELEASED 18
#define EVENT_CALL (EVENT_FOR_ALL | 43)	/* gp_call_all */
#define EVENT_LEVEL_VARIABLE (EVENT_FOR_ALL | 44)	/* one was made or set */
#define EVENT_LINE_CUE (EVENT_FOR_ALL | 45)	/* a cue in the line that is spoken has come (line_cues_send) */

/* ---- files and the heap ---- */

/* Pools of equal-sized records (draw.c). */
typedef struct HandlePool HandlePool;
/* An open file: a record of the file pool.  Its members need <libcd.h> first. */
typedef struct OpenFile OpenFile;
#ifdef _LIBCD_H_
struct OpenFile {
	char path[64];
	CdlFILE file;	/* where the file is on the disc, and its size */
	int position;	/* the byte a read at offset -1 starts from */
	int start;	/* where the data begins inside `file`: a member of BLASTO.DAT */
};
#endif
/* called when a queued read is done, with where the data is (0: there is no such file) and the request's argument */
typedef void (*CdRequestDone)();
/* asked on every step whether a request still waiting is already done */
typedef int (*CdRequestPoll)(unsigned char *base, int argument);
/* CdRequest.state: what the drive does for a request next */
#define CD_SEEK 2	/* it has not begun: find its place */
#define CD_SEEK_AGAIN 4	/* the drive was not ready */
#define CD_FIRST_SECTOR 5	/* into the sector buffer; with `pad` everything at once */
#define CD_WHOLE_SECTORS 6	/* those in between, straight to where they go */
#define CD_LAST_SECTOR 7
/* CdRequest.busy */
#define CD_WAITING 0
#define CD_RUNNING 1
#define CD_DONE 2	/* CdlComplete, as the drive answered */
/* A queued CD read.  A pool element holds the request and, behind it, a copy taken when it was pushed. */
typedef struct CdRequest {
	int serial;
	int state;	/* CD_SEEK ... */
	struct OpenFile *file;
	int offset;
	int length;
	void (*callback)(unsigned char *base, int argument);
	CdRequestPoll poll;
	CdRequestDone done_callback;	/* called once the request has finished and left the queue */
	int priority;	/* negative: a function that returns it */
	int argument;
	int busy;	/* CD_WAITING ... */
	unsigned char *base;
	unsigned char *destination;
	struct CdRequest *next;
	int unused_zero;	/* set to 0; nothing reads it */
	int pad;	/* the buffer is 4 KB larger */
	int start_offset;	/* where the data starts in its first sector */
	int auto_close;
} CdRequest;

/* a store here raises an address error: the game's way to crash on purpose */
#define CRASH_ADDRESS ((int *)-1)

/* A failed drive operation: record the error, forget the drive's position, release the queued request and
   remove the callback. */
#define CD_FAILED(error, set_callback) \
	do { \
		cd_failed = 1; \
		cd_unused_error_code = (error); \
		cd_next_sector = -1; \
		buffered_sector = -1; \
		cd_queue_head->busy = 0; \
		set_callback(0); \
	} while (0)

/* One entry of the LFS catalogue, the data file's directory (lfs.c).  A directory's start is
   minus the entry number of its first child. */
typedef struct {
	char name[16];
	int start;	/* offset in the data file */
	int size;
} LfsEntry;

/* The game's heap.  The word before a block in use holds its size in bytes (that word included) under a tag byte. */
#define HEAP_SIZE_BITS 0x00FFFFFF
#define HEAP_TAG_BITS 0xFF000000
#define HEAP_USED_TAG 0xAA000000
/* A block of the heap's free list; size is in bytes and includes this header. */
struct FreeBlock {
	struct FreeBlock *next;
	struct FreeBlock *previous;
	unsigned int size;
};

/* ---- sound ---- */

/* A loaded sound bank. */
typedef struct SoundBank {
	int form;
	struct SoundDescriptor *sounds;
	int vab;		/* SsVabOpenHead's id */
	unsigned int info;	/* low byte: how many sounds; BANK_FIXED: the banks have been linked (banks_link) */
} SoundBank;

/* One group of 15 lines in an XA file: how far into the file it starts. */
typedef struct {
	int offset;
} XaGroup;

/* A loaded XA table (sound.c loads it, audio.c registers and plays it): its id, its file's CD path, the sector the file
   starts at (looked up when it is registered) and its groups of lines. */
typedef struct {
	int id;
	char path[128];
	int start;
	XaGroup group[0];
} XaTable;

/* The music sequence handle is the loaded MMD file's own header: music_sequence_open stores the file's address in
   song_records[slot] and writes the SsSeqOpen / SsSepOpen access number into it.  The SEQ or SEP data follows
   the header. */
#define MUSIC_SEQ 0	/* `kind`: a SEQ; anything else: a SEP */
struct MusicSeq {
    int name;             /* what seq_find_named looks for */
    short kind;           /* MUSIC_SEQ, or a SEP */
    short tracks;         /* SEP track count */
    int bank_id;          /* for sound_bank_find */
    short access;         /* SsSeqOpen / SsSepOpen result */
    short pad_14;
    unsigned long data[1]; /* the SEQ/SEP data (+16) */
};

/* FadeEntry.mode */
#define FADE_EACH_TICK 0	/* a step in each tick */
#define FADE_SLOW 1	/* a step of one in every `reload` ticks */
/* One entry of the sound-command list (28 bytes; vab_fade_table holds 8, audio_command_tick walks the list through `next`):
   what to do (`command`) to which sound (`bank`, `id`), one `step` per visit toward `target`. */
typedef struct FadeEntry {
    short command;	/* FADE_NOTE ... */
    short id; /* -1 = free */
    struct SoundBank *bank;
    unsigned short reload;
    short step;
    short countdown;
    short mode;	/* FADE_SLOW ... */
    short target;
    short travelled;
    short stop_when_done;
    short pad_22;
    struct FadeEntry *next;
} FadeEntry;

/* The sound banks: the four letters of a file in AUDIO (sound_file_name), turned round, as they lie in memory. */
#define AMFX 'xfma'	/* these three are in every level */
#define BL01 '10lb'
#define BD01 '10db'
#define EN01 '10ne'	/* and one of these five */
#define EN02 '20ne'
#define EN03 '30ne'
#define EN04 '40ne'
#define ENRB 'brne'
#define AM01 '10ma'	/* and one of these four */
#define AM02 '20ma'
#define AM03 '30ma'
#define AMVT 'tvma'
#define SHLL 'LLHS'	/* the front end's only one */

/* Per-level sound record (80 bytes; the list ends at the record named "NULL"). */
typedef struct {
    char name[12];
    int bank[8];                 /* its banks, 0: none */
    int bank_count;
    char seq_name[12];
    char vab_name[12];
    short track;
    short reverb_type, reverb_depth;
    short step_sound;            /* the ground kind a step falls back on */
} LevelBanks;

/* The sound system's state words. */
typedef struct {
    int music_active;            /* a music bank load is in flight */
    int music_index;             /* the music bank being loaded, -1 for none */
    SoundBank *music_header;     /* the header of the music bank being loaded */
    u_char *music_read_buffer;   /* the block read from CD, freed when its upload is done */
    int play_when_loaded;        /* the music is played as soon as it is loaded (music_load_and_play), not only made ready */
    int music_request_pending;   /* a music bank asked for while the load was running */
    int music_request_index;
    int loading;                 /* sound banks of the new level are being loaded */
    int level;                   /* the level whose banks are being loaded, -1 for none */
    SoundBank *bank_header;      /* the header of the bank being loaded */
    u_char *read_buffer;         /* the block read from CD, freed when the upload is done */
    int pad_C0;
    int request_pending;         /* a level asked for while the load was running */
    int request_level;
} SoundState;

/* The 24-byte record of one sound-load callback (a record of read_copy_pool): its state and the offset added to the data read. */
typedef struct { int state; int pad_04[4]; int data_offset; } SoundLoadTask;

#define SOUND_STOPPING 1	/* EntitySound.flags: it fades out; its volume does not follow the distance any more */
#define SOUND_DOPPLER 666	/* EntitySound.tag of the sounds that sound_doppler bends */
/* A sound an entity plays: on the entity's own list and on the list of all of them. */
typedef struct EntitySound {
	struct EntitySound *next, *previous;
	struct EntitySound *all_next, *all_previous;
	int flags;
	int pad14;
	int bank;
	int voice;		/* what sound_play gave */
	int tag;		/* how the scripts ask for it; SOUND_DOPPLER: its note follows its speed */
	int timer;
	int volume_adjust;	/* added to the volume set by distance (sound_3d_apply) */
	int note_adjust;	/* added to the note (sound_doppler, the scripts) */
} EntitySound;

/* `step`: how the foot comes down, together with the kind of ground (GROUND_KIND) */
#define STEP_LEFT 256
#define STEP_RIGHT 512
#define STEP_LANDING 1024
#define STEP_FALL 1280

/* ---- pictures ---- */

/* The palette position packed in TextureImage's clut: the low byte is the line, the next four bits pick the
   column (none: x 768; otherwise 704 plus 64 for each). */
#define CLUT_X(packed) ((packed) & 0xF00 ? (((packed) >> 8) << 6) + 704 : 768)
#define CLUT_Y(packed) ((packed) & 0xFF)

/* Where a texture sits in video memory. */
typedef struct {
    unsigned char width;
    unsigned char height;
    unsigned x : 10;
    unsigned y : 10;
    unsigned bits : 4;
    unsigned char cell;          /* the allocator's cell number at its level */
    unsigned char column;
    unsigned char row;
    unsigned clut : 12;
    unsigned level : 4;
    unsigned char mask;          /* the quarters of the cell it takes */
} TextureImage;

/* One texture of the loaded list, found by its name. */
typedef struct TextureNode {
    struct TextureNode *next;
    struct TextureNode *previous;
    char name[8];
    char pad_10[8];
    int references;
    TextureImage image;
    int pending;           /* no picture yet; 2: its file has arrived */
    int file_offset;       /* of the TIM inside `file` */
    unsigned char *file;          /* the loaded file, freed after the upload */
} TextureNode;

/* ModelTexture.flags */
#define TEXTURE_HAS_PLACE 1	/* in video memory */
#define TEXTURE_IS_THERE 2	/* its pixels are in it */
/* A texture of a model or a level in video memory (40 bytes; global_texture_list holds a level's 190). */
typedef struct ModelTexture {
	TextureImage image;
	unsigned clut_x : 10;
	unsigned clut_y : 10;
	unsigned bits : 4;
	unsigned char flags;		/* +0x0F: TEXTURE_HAS_PLACE ... */
	unsigned char u, v;		/* its corner in the texture page */
	unsigned char width, height;
	unsigned short texture_page, clut;
	short users;			/* +0x18: the cells that show it */
	short level_users;		/* the levels and models that list it; 0: a free record */
	unsigned char pad_1C[4];
	char name[8];
} ModelTexture;

/* The kinds of faces, called as LIBGPU.H calls their primitives */
#define SHAPE_F3 0
#define SHAPE_G3 1
#define SHAPE_FT3 2
#define SHAPE_GT3 3
#define SHAPE_F4 4
#define SHAPE_G4 5
#define SHAPE_FT4 6
#define SHAPE_GT4 7
#define SHAPE_MIRROR 16	/* a triangle that shows its surroundings (draw_env_mapped) */
#define SHAPE_TWO_SIDED 17	/* a textured triangle seen from both sides */
#define SHAPE_HIDDEN 20		/* TaggedFace.type: a face that is not drawn, only collided with */
#define SEMI_TRANSPARENT 2	/* in the code beside a colour: it is mixed with what is behind it */

/* ---- the level's records ---- */

/* The head of a .BLF level file. */
typedef struct BlfHeader {
	int cells_x, cells_y, cells_z;		/* cells_y is always 1 */
	int origin_x, origin_y, origin_z;
	int cell_size_x, cell_size_y, cell_size_z;
	int file_size;
	int cells_end;
	int names_offset;	/* the 64 names of its tagged faces' scripts */
	int objects_offset, object_count;
	int markers_offset, marker_count;
	int texture_count;
	int links_offset, link_count;
	int version;
	int texture_names_offset;
	int pad_54[6];
} BlfHeader;

/* The head of a cell, in the file's table and in front of the cell's data.  Of the 20 face types a level uses 1 (three
   colours), 3 (textured) and 17 (textured, both sides). */
typedef struct BlfCell {
	int data_offset;
	short face_counts[20];
	short drawn_counts[20];	/* the rest are only collided with */
	short texture_count;
	char pad_56[2];
	int textures_offset;
	int texture_data_size;	/* in the file, of the pictures; in the file's table, of the list of them */
} BlfCell;

/* A face as the level and the models store it.  The vertices are packed one word each with the face's own data in every
   fourth halfword.  Three colours follow the core (type 1), for a textured face the texture coordinates as well. */
typedef struct LevelFace {
	short normal_x, normal_y, normal_z;
	short plane_distance;		/* of its plane from the cell's corner, along the normal; and how the plane lies (PLANE_LEVEL ...) */
	short x0, y0, z0;
	short ground;			/* GROUND_KIND ..., FACE_OPEN ...; bits 10-15: the name of its script, from 1 */
	short x1, y1, z1;
	unsigned short tag;		/* the upper byte: the tag scripts know it by */
	short x2, y2, z2;
	unsigned short farther_back;	/* bits 0-3: how much farther back it is sorted, in steps of 32; bits 4-7: 0 */
	CVECTOR colours[3];		/* +0x20 */
	unsigned char u0, v0;		/* +0x2C */
	unsigned short clut;
	unsigned char u1, v1;
	unsigned short texture_page;
	unsigned char u2, v2;
	unsigned short texture;		/* index in the level's texture_slots */
} LevelFace;

/* LevelFace.ground: the kind of ground and a few more bits; bits 10-15 are the name of its script, from 1.  The kinds 4 and 6
   are no safe place to go back to, and while a script keeps the player from harm they cannot be entered. */
#define GROUND_KIND 15
#define GROUND_CEILING 5
#define GROUND_DEADLY 7
#define GROUND_EDGE 10	/* the companion and the enemies stop in front of it */
#define GROUND_STREAM 11	/* what stands in it is carried along */
#define GROUND_OPEN 14	/* everything goes through */
#define GROUND_HURTS 15
#define FACE_LETS_SHOTS_THROUGH 0x10
#define FACE_CAMERA_LOW 0x20	/* the camera comes down while the player stands on it */
#define FACE_STAYS_IN_GROUP 0x40	/* as long as its cell is loaded */
#define FACE_WHOLE 0x80	/* it is never cut up, and drawn beside the picture too (blf_emit_g3_near) */
#define FACE_OPEN 0x100	/* rays pass through it */
#define FACE_TEXTURE_MOVES 0x200	/* as the variables CONDIRX, CONDIRY and CONDIRZ say; what touches it is carried along */
/* LevelFace.plane_distance, the two lowest bits: how it lies (face_init) */
#define PLANE_LEVEL 1	/* rays up and down can meet it */
#define PLANE_UPRIGHT 2	/* rays to the sides can */

#define HIDDEN_FACE_SIZE 32	/* a face that is only collided with ends in front of the colours */

/* A face scripts can change (76 bytes): what it looked like when it was loaded. */
typedef struct TaggedFace {
	struct TaggedFace *next, *previous;			/* the group's */
	struct TaggedFace *next_in_cell, *previous_in_cell;
	struct TaggedFaces *group;
	struct LevelCell *cell;	/* 0: the face of a model */
	SVECTOR corners[3];	/* relative to position */
	VECTOR position;	/* the cell's corner; 0 for a model */
	unsigned char u0, v0, u1, v1, u2, v2;	/* relative to the texture's corner */
	unsigned char tag;
	unsigned char type;	/* SHAPE_G3, SHAPE_GT3 or SHAPE_HIDDEN */
	LevelFace *face;
} TaggedFace;

/* The faces of one cell, or of one entity's model, that share a script and a number; the script drives the group
   (192 bytes). */
typedef struct TaggedFaces {
	ScriptOwner scripts;
	struct TaggedFaces *next, *previous;		/* all groups */
	struct TaggedFaces *next_sibling, *previous_sibling;	/* those of the cell or the entity */
	struct PlayerEntity *entity;	/* 0: the faces of a level's cell */
	int name;		/* the script's name, from 1, in the level's or the model's list */
	int number;
	int face_count;
	unsigned char pad_34[16];
	int cell_loaded;	/* 1 while its cell is loaded */
	int sprites, more_sprites;	/* sprite records, four each, let go with it; no code sets them */
	VECTOR position;	/* where it stands (tagged_faces_make) */
	struct LevelNode *level;
	unsigned char pad_64[4];
	struct LevelCell *cell;
	TaggedFace *faces;
	struct EntityTexture *textures;	/* those its script gave it by name (tagged_faces_texture_add) */
	struct EntitySound *sounds;
	unsigned char pad_78[4];
	struct GameState *game;
	unsigned char pad_80[64];
} TaggedFaces;

/* How many faces a cell in memory has. */
typedef struct CellFaces {
	int data_offset;
	short coloured_count, textured_count, two_sided_count;		/* faces that are drawn */
	short coloured_hidden, textured_hidden, two_sided_hidden;	/* and those only collided with */
} CellFaces;

/* A cell of a level in memory: a level caches 100 of them, by its x and z modulo 10 (level_cell_find). */
typedef struct LevelCell {
	BlfCell *data;
	CellFaces faces;
	int texture_count;
	int textures_file_offset;
	int texture_data_size;	/* nothing reads it */
	int textures_offset;	/* in data */
	short x;		/* -1: free */
	char pad_26[2];
	short z;
	char pad_2A[2];
	TaggedFaces *tagged_groups;
	TaggedFace *tagged_faces;
} LevelCell;

/* Where a cell is in the file and how large. */
typedef struct CellFile {
	int offset, size;
	unsigned char texture_count;
	unsigned char pad_9[3];
} CellFile;

/* The passage to another level; its index is the passage's number. */
typedef struct LevelLink {
	int x, y, z;
	int level;
} LevelLink;

/* A model that belongs to the level file (184 bytes): first what a .BLO file begins with. */
typedef struct BlfObject {
	int size_x, size_y, size_z;
	int centre_x, centre_y, centre_z;
	int file_size;
	unsigned char pad_1C[100];
	int x, y, z;		/* +0x80 */
	unsigned char pad_8C[8];
	char name[8];
	int file_offset;	/* +0x9C */
	char script[8];
	int radius;		/* +0xA8: the length of its size, / 64 */
	unsigned char pad_AC[12];
} BlfObject;

#define NEVER_AGAIN 0x7FFFFFFF	/* a spawn_time that never comes */
/* SpawnEntry.kind */
#define SPAWN_ENEMY 1
#define SPAWN_BABE 2	/* or a cage with one */
#define SPAWN_POWERUP 3
#define SPAWN_OTHER 4
/* the attributes the code asks for (spawn_attribute_get); 4 to 10 and 16 to 19 are for the scripts of the entity, 6 or 16 is the number of a babe */
#define AT_X 0	/* where it is spawned */
#define AT_Y 1
#define AT_Z 2
#define AT_HEADING 3
#define AT_BABE 6	/* a BABE: which one it is */
#define AT_GROUP 11	/* PlayerEntity.group */
#define AT_CAGE_BABE 16	/* a CAGE: which babe sits in it */
#define AT_ARRIVAL_FLAG 20	/* of the level, set when it arrives */
#define AT_DEATH_FLAG 21	/* and when it dies */
#define AT_PRIORITY 22	/* with which its model is read */
#define AT_DISTANCE 31	/* spawned when the player is this near; 0: by its size */

/* Something a level can spawn (nmc_spawn_record; 32 bytes). */
typedef struct SpawnEntry {
	struct SpawnEntry *next, *previous;
	unsigned char model, script;	/* indices in the table of names */
	unsigned char kind;		/* SPAWN_ENEMY ... */
	unsigned char attribute_mask[5];	/* which of its 36 attributes are not 0 */
	int *attributes;		/* those, one after the other (spawn_attribute_get) */
	int spawn_time;			/* not before this tick, or NEVER_AGAIN */
	struct PlayerEntity *entity;	/* what it spawned */
	unsigned short distance;	/* spawned when the player is this near */
	unsigned char unlimited;	/* it does not count as an enemy to spawn */
	unsigned char spawn_count;
} SpawnEntry;

/* A place on the ways of a level's entities. */
typedef struct Waypoint {
	int x, y, z;
	int flags;
} Waypoint;

/* The state of a level that a saved game keeps (nmc_state_init; 4528 bytes): what the level's .NMC file holds. */
typedef struct NmcLevel {
	int spawn_count;
	SpawnEntry *spawn_entries;
	int unused_word;		/* taken over from the file; nothing reads it */
	Waypoint waypoints[256];	/* +0xC */
	unsigned char unused_block[256];	/* likewise; 0 in most files */
	short timing_patterns[50];	/* +0x110C: 16 bits each; scripts go through them in time and are on or off by the bit they are at */
	unsigned char pad_1170[4];
	VECTOR starts[3];		/* +0x1174: where the player enters */
	int start_headings[3];		/* +0x11A4: and the way the player faces there */
} NmcLevel;

/* A cell's state, in the word a level keeps for it: what is done for it, and where what was read for it lies. */
typedef union CellState {
	int word;
	struct {
		unsigned char address[3];	/* its textures', while they are read */
		signed char step;	/* CELL_READING, ... */
	} parts;
} CellState;

#define cell_step(state) ((state)->word >> 24 & 0xFF)
#define cell_step_set(state, step) ((state)->word = (state)->word & 0xFFFFFF | (step) << 24)
#define cell_memory(state) nextPrim(state)	/* LIBGPU.H: the tag of a primitive keeps an address in the same way */
#define cell_memory_set(state, address) setaddr(state, address)
#define NO_CELL_MEMORY 0x80000000		/* what it gives when there is none */
#define CELL_READING 2		/* 0: not read yet; its faces are being read */
#define CELL_READY 4		/* it can be drawn */
#define CELL_FAILED 5		/* the reading failed, or it holds too much */
#define CELL_READ 6		/* its faces are there */
#define CELL_TEXTURES_READ 7	/* its textures as well, but not yet in video memory */
#define CELL_TEXTURES_READING 8
#define CELL_TEXTURES_LOADED 9	/* they are in video memory */
#define CELL_READING_GROUP 12	/* its faces are being read with its neighbours' */

/* LevelNode.loaded */
#define LEVEL_READING 0
#define LEVEL_LOADED 1
#define LEVEL_LEAVING 2	/* its entities are gone; what it holds is given back ten frames later */

/* A loaded level (level_node_allocate; 304 bytes). */
typedef struct LevelNode {
	ScriptOwner scripts;
	struct LevelNode *next, *previous;
	struct GameState *game;
	BlfHeader *header;
	CellState *cell_states;	/* for each cell */
	LevelCell *cells;	/* [100] */
	BlfObject *objects;
	struct OpenFile *file;
	CellFile *cell_files;
	VECTOR *markers;	/* places scripts know by number */
	NmcLevel *saved;
	LevelLink *links;	/* [150] */
	char (*tag_names)[8];	/* [64]: the scripts of its tagged faces */
	SpawnEntry *next_spawn;	/* level_spawn_tick goes on from here */
	short *flag_numbers;	/* [64]: the flags set from the start */
	unsigned char *flags;	/* [512]: the scripts' */
	unsigned char *map;	/* a bit for each cell: seen */
	struct EntitySound *sounds;
	short *texture_slots;
	char (*texture_names)[8];
	unsigned char *read_buffer;	/* nmc_level_read's */
	VECTOR offset;		/* what to take from the file's positions so that the levels meet */
	int number;
	int serial;		/* tells two loads of one level apart */
	int start_time;
	int loaded;		/* LEVEL_READING ... */
	int visible;
	int leaving_since;	/* the frame in which its spawns were freed; -1: it is not being left */
	int faces_reach;	/* how far above and below the camera its faces are drawn (blf_emit_g3_far), 0: 9500 */
	int enemies_left;	/* spawns of enemies that are not over, counted by level_spawn_tick in a round through the list; -1: none
				   was left and the script newcont has given a continue; -2 at first */
	int enemy_count;	/* all spawns of enemies in its .NMC file; -2 until it is read */
	int waiting_cells;	/* read, not yet ready to draw */
	int draw_distance;
	unsigned char pad_A4[96];
	int reads_running;
	int texture_reads_running;
	int background_red, background_green, background_blue;
	int background;		/* the number of its picture */
	VECTOR start_position;	/* where the player starts */
	int ready;		/* its .NMC file is read */
} LevelNode;

/* A passage between two levels (LEVELS.LK; level_link_map, 50 rows of 28 bytes). */
typedef struct LevelPassage {
	char from[12], to[12];
	short direction;	/* 1: opens only in `from`; 2: only in `to`; 3: in both */
	short distance;		/* the other level is loaded when the player is this near */
} LevelPassage;

/* ---- models ---- */

/* The head of a .BOF file, a jointed model (160 bytes). */
typedef struct BofHeader {
	int magic;		/* 0x0BADCAFE */
	int joint_count;
	int frame_count;
	int version;		/* 0x103 */
	int frame_size;
	int file_size;
	int face_counts[20];
	int texture_count;
	int textures_offset;
	int textures_end;	/* the loaded copy leaves the textures out */
	int pad_74[7];
	int faces_offset;
	int vertices_offset;	/* the vertices of each joint */
	int frames_offset;
	int joints_offset;
} BofHeader;

/* The head of a .BLO file, a model without joints (184 bytes). */
typedef struct BloHeader {
	int size_x, size_y, size_z;
	int centre_x, centre_y, centre_z;
	int file_size;
	int face_counts[20];
	int texture_count;
	int textures_offset;
	int faces_offset;
	int file_end;
	int textures_size;			/* +0x7C; the loaded copy leaves the textures out */
	unsigned char pad_80[16];
	unsigned char shared_textures;	/* its textures are found by name, not in the file */
	unsigned char first_marker;	/* among the level's; gp_model_marker_get */
	unsigned char marker_count;	/* how many of them are its own */
	unsigned char pad_93;
	char name[8];			/* +0x94: the object's, as in BlfObject */
	unsigned char pad_9C[20];
	int unused_word;		/* only gp_solid_word_get reads it, which no script calls; 0 in all but four of the files */
	char pad_B4[4];
} BloHeader;

/* A loaded model, by name (blo_instantiate, bof_load; 100 bytes). */
typedef struct Model {
	ScriptOwner scripts;
	struct Model *next, *previous;
	unsigned char name[24];		/* a number in it tells variants apart (entity_info_number) */
	int face_count;
	short users;			/* entities; at 0 it may be freed */
	int texture_count;
	int joint_count;
	unsigned char pad_44[4];
	int last_use;			/* the tick */
	int vertex_count;		/* of all joints; nothing reads it */
	unsigned char pad_50[4];
	BofHeader *jointed;		/* one of the two is 0 */
	BloHeader *solid;
	char (*tag_names)[8];		/* the scripts of its tagged faces */
	ModelTexture *textures;
} Model;

/* ---- entities ---- */

/* A texture an entity holds by name: a record of entity_texture_pool's pool on the entity's list (entity_texture_add). */
typedef struct EntityTexture {
	char name[8];
	struct EntityTexture *next;
} EntityTexture;

/* What an entity turns, aims or looks at. */
typedef struct EntityTarget {
	struct PlayerEntity *entity;	/* 0: the point x, y, z; 1: the angles x, y, z */
	int x, y, z;
	int speed;
} EntityTarget;

/* PlayerEntity.animation_state and second_state */
#define ANIMATION_NEW -1	/* just chosen */
#define ANIMATION_BLENDS 0	/* on the way to its first frame */
#define ANIMATION_BEGINS 1	/* there */
#define ANIMATION_RUNS 2
#define ANIMATION_ENDED 3	/* at its last frame, or it begins again */
/* An entity: the player, the camera, everything a level spawns (entity_spawn; 1168 bytes).  Scripts read and write its
   fields by offset, so several serve other purposes there. */
typedef struct PlayerEntity {
	ScriptOwner scripts;
	struct PlayerEntity *sibling, *previous_sibling;	/* +0x14: entity_tree_mark walks sibling and child */
	struct PlayerEntity *next_active, *previous_active;	/* all entities */
	struct PlayerEntity *parent;	/* +0x24: entity_sounds_tick follows it up to the root */
	struct PlayerEntity *child;	/* +0x28 */
	struct PlayerEntity *watched;	/* +0x2C: whom the camera follows */
	unsigned char pad_030[8];
	struct TaggedFaces *tagged_groups;
	struct ScriptObject *object;	/* +0x3C: the shared object it holds */
	struct PlayerEntity *next_object_user, *previous_object_user;
	struct LevelNode *level;	/* +0x48: the level that spawned it */
	unsigned char pad_04C[4];
	struct SpawnEntry *spawn_entry;	/* +0x50 */
	struct PlayerEntity *other;	/* +0x54: who attacked it, whom it shoots at, ...: the scripts' */
	struct PlayerEntity *second_target, *third_target;	/* a shot's, behind `other` */
	struct PlayerEntity *companion;	/* +0x60: it plays this one's animations along with it (animation_blend) */
	struct Model *model;		/* +0x64 */
	struct GameState *game;
	void *model_faces;		/* +0x6C */
	void *other_faces;		/* +0x70: drawn in place of the model's */
	struct BloHeader *baked_pose;	/* +0x74: the model's faces in one pose (entity_pose_bake) */
	void *shown_face;		/* +0x78: made by gp_face_set */
	void **block_to_free;		/* where the address of a block stands that is freed with it; only a script could set it */
	MATRIX matrix;			/* +0x80: its place in the view */
	void (*think)(struct PlayerEntity *entity);	/* +0xA0: called every frame (entities_tick) */
	struct Model *second_model;	/* +0xA4: its vertices are drawn in place of the first's */
	unsigned char script_bytes[16];	/* +0xA8: the scripts' (gp_script_byte_get); first the spawn entry's attributes 7-10 */
	unsigned char pad_0B8[12];
	int defined_class;		/* +0xC4: the class a CHARDEF script is filling in */
	int flags;			/* +0xC8: ENTITY_ARMOURED ... */
	int shadow_effect;		/* +0xCC: the sprite of its plain shadow; 666: to be spawned */
	int bound_y;			/* +0xD0: the height of the floor below it, also while it rises (entity_move) */
	int shadow_size;		/* +0xD4: the nearer the floor, the larger */
	int other_floor_face;		/* +0xD8: the floor found while shadow_effect is set */
	int shadow_enabled;		/* +0xDC: 0: the plain shadow is hidden, as while the real one is drawn */
	u_long shadow_list[2];		/* +0xE0: what is drawn into its shadow, a list for each buffer */
	int clip_low, clip_high;	/* +0xE8: only its part between these heights is drawn, when they differ */
	VECTOR offset;			/* +0xF0: turned by gp_offset_turn */
	VECTOR home_position;		/* +0x100: where it was spawned */
	int contact_kind;		/* +0x110: what touching it does (entity_contact_react), one bit each */
	int contact_flags;		/* +0x114: what it touches now */
	int floor_face, wall_face, ridden_face;	/* +0x118: the faces it touches: cell and index (touched_face_get) */
	short unused_cell_x, floor_cell_x, wall_cell_x, ridden_cell_x;
	short unused_cell_z, floor_cell_z, wall_cell_z, ridden_cell_z;	/* touched_face_get counts them from 1: the first is only set to 0 */
	unsigned char pad_134[4];
	struct LevelNode *floor_level, *wall_level, *ridden_level;	/* +0x138 */
	struct PlayerEntity *unused_entity, *floor_entity, *wall_entity, *ridden_entity;	/* +0x148: whose faces they are */
	short gravity;			/* +0x154 */
	short ground_damping;
	VECTOR damping;			/* +0x158: 4096: it stops at once */
	int probe_mask;			/* +0x168: what entity_move looks for */
	int faces_kept, faces_keep_time;	/* +0x16C: frames until entity_move looks again */
	VECTOR last_position;		/* +0x174: after the last move */
	VECTOR before_last_position;	/* +0x184 */
	int nearest_distance;		/* +0x194: reset by entity_move */
	int player_distance_squared;	/* +0x198 */
	int distance_squared;		/* +0x19C: from the view point, this frame (the sounds' volume and Doppler) */
	int last_distance_squared;	/* +0x1A0: the same, last frame */
	int script_tag;			/* +0x1A4: event_broadcast finds entities by it */
	EntityTarget track, aim, look;	/* +0x1A8: for the body, its aim and its head */
	VECTOR safe_position;		/* +0x1E4: the last place it stood on */
	VECTOR position;		/* +0x1F4 */
	short width, height, ray_radius;	/* +0x204: from its class */
	short radius;
	SVECTOR middle;			/* +0x20C: vy: how far its feet are below its place (gp_middle_set): half its height when its place is its middle */
	VECTOR push;			/* +0x214: what moving floors add, for one frame */
	VECTOR velocity;		/* +0x224 */
	SVECTOR thrust;			/* +0x234: added to the velocity, turned by the rotation */
	SVECTOR rotation;		/* +0x23C */
	unsigned char pad_244[16];
	SVECTOR scale;			/* +0x254: 4096 is full size */
	VECTOR trail_position;		/* +0x25C: shot_trail_draw */
	int sight_pitch;		/* +0x26C: the middle of what it sees, up or down */
	int sight_extra, near_extra;	/* +0x270: added to the squares of the class's ranges */
	unsigned char pad_278[4];
	int surface_height;		/* +0x27C: of the water; FAR_BELOW where there is none */
	int tint;			/* +0x280 */
	int sort_offset;		/* +0x284: how much farther back its faces are sorted (mesh_emit_g3, blf_emit_g3_far) */
	int split_joint;		/* +0x288: the joints from here on follow the second animation; 0: all the first */
	int root_height_fixed;		/* +0x28C */
	short frame_stepped;		/* +0x290 */
	short animation_rate;
	int animation_state;		/* +0x294: ANIMATION_NEW ... */
	int animation;			/* +0x298 */
	int second_state;
	int second_animation;		/* +0x2A0 */
	int frame, next_frame;		/* +0x2A4: in 256ths */
	int second_frame, second_next_frame;	/* +0x2AC */
	int frame_step;			/* +0x2B4: 256: one frame a tick */
	int animation_set;		/* +0x2B8: the player's: the way to move and its variant */
	unsigned char pad_2BC[4];
	int last_animation_set;		/* +0x2C0 */
	int extra_set_played;		/* 1: the set (5 and up) is one for an occasion, not for a way to move */
	int class_index;		/* +0x2C8: -1: none */
	unsigned char pad_2CC[4];
	int unused_animation_word;	/* set when the player's animations start; nothing reads it */
	unsigned char pad_2D4[4];
	int unused_animation_word_2;	/* the same */
	unsigned char pad_2DC[4];
	int second_class_index;		/* +0x2E0: whose animations the second animation is one of (second_animation_first_frame) */
	unsigned char pad_2E4[4];
	int aim_joint, look_joint;	/* +0x2E8: joints turned by the angles here, not by the animation; 64: none */
	short aim_turn_x, aim_turn_y, aim_turn_z;	/* +0x2F0 */
	short eye_height;		/* +0x2F6 */
	SVECTOR look_turn;		/* +0x2F8 */
	int body_joint;			/* +0x300 */
	int unused_joint;		/* set by a script native; nothing reads it */
	SVECTOR body_turn;		/* +0x308 */
	unsigned char pad_310[8];
	int root_joint;			/* +0x318 */
	int scaled_joint;		/* +0x31C: scaled by joint_scale */
	VECTOR root_move;		/* +0x320: how far the animation moved the root joint */
	VECTOR root_position;		/* +0x330 */
	VECTOR root_turn;		/* +0x340: its turn in the frame before (12 bits a circle) */
	SVECTOR joint_scale;		/* +0x350 */
	int gun_joint, vehicle_joint;	/* +0x358: the joints, from 1, they hang on */
	struct PlayerEntity *gun, *vehicle;	/* +0x360: the HUD looks at the second (gp_blasto_emblem) */
	SVECTOR light_direction;	/* +0x368: this entity's own third light direction */
	unsigned char light_red, light_green, light_blue;	/* +0x370: and its colour */
	unsigned char pad_373;
	int free_calls;			/* +0x374: entity_free lets the first two pass */
	int shot_joint;			/* +0x378: the joint its class's shots start from */
	int behaviour;			/* +0x37C: what entity_think_default does for it, one bit each */
	int contacts;			/* +0x380: all contacts since a script read it */
	short probe_reach;		/* +0x384 */
	unsigned char pad_386[2];
	/* +0x388: 36 bytes that each kind of entity uses in its own way.  The attributes of the spawn entry stand there first, as the
	   level's author set them; the scripts use the words by their offsets, for more kinds than the C does. */
	union {
		struct {
			int attribute_4, attribute_5, attribute_6;	/* the numbers spawn_attribute_get knows them by */
			unsigned char pad_394[8];
			int attribute_16, attribute_17, attribute_18, attribute_19;
		} spawned;
		struct {
			int held_heading;	/* VIEW_HELD: how the entity it turns around stands */
			unsigned char pad_38C[8];
			short view;		/* how it looks at what it watches (VIEW_BEHIND ...) */
			short unused_start;	/* 13 from the start; nothing reads it */
			unsigned char pad_398[2];
			short unused_accept;	/* 0 when a new place is accepted; nothing reads it */
		} camera;
		struct {
			unsigned char pad_388[8];
			int jump_speed;		/* upwards: -60, with a companion -75, more while cross is held; 0: no jump runs */
			short animation_frames;	/* how long the animation has run: a jump pushes for its first 5, a death ends after 30 */
			short turn_frames;	/* how long left or right has been held, 1 to 10: the turn is the faster */
			short jump_frames;	/* in which cross still jumps: 4 after the ground was left */
		} player;
		struct {	/* the jet pack */
			unsigned char pad_388[12];
			short left_thrust;	/* frames the jet still burns */
			short fuel;		/* 3000: full; below 300 it smokes, at 0 it carries nobody */
			short right_thrust;
		} vehicle;
		struct {
			unsigned char pad_388[12];
			short frames;		/* it has flown; the scripts count it */
			short trail_length;	/* the tail's, in steps of trail_position */
			short trail_pieces;	/* that fade out behind the tail, up to 10 */
			short trail_flags;	/* TRAIL_PIECES: it has those pieces ... */
			int blocked;		/* 1: a wall or an entity stands between the shooter and it */
			int flight_time;	/* frames until it ends; 0: 20 (the script defshot) */
			int emitter;		/* of the sprites that follow it */
			int speed;		/* its weapon's */
		} shot;
		struct {	/* a shot of a flame thrower (WEAPON_FLAME, WEAPON_ENEMY_FLAME) */
			unsigned char pad_388[12];
			short frames_left;	/* it burns; it gets darker with them */
			unsigned char pad_396[2];
			short only_seen;	/* 1: it touches nobody (the script flames) */
			short size;		/* of its sprite */
		} flame;
		struct {
			unsigned char pad_388[28];
			int hostile;		/* 1: an enemy shot it: what hatches goes for the player */
		} egg;
		struct {
			unsigned char pad_388[12];
			short number;		/* which item it is (gp_item_apply) */
			short number_given;	/* 3: `number` says it; else its model's name does */
			short ammunition;
			short options;		/* ITEM_STAYS ... */
		} item;
		struct {	/* the jet of gp_steam_effect, when it dies down (the script STMUP) */
			unsigned char pad_388[28];
			int pieces_left, pieces_full;	/* how many of its quads are left, and how many it had */
		} steam;
		struct {	/* what the camera watches */
			unsigned char pad_388[20];
			int turn_part, move_part;	/* the camera turns and moves by 1 / this of what is left each frame; 0: at once */
		} watched;
		struct {
			unsigned char pad_388[20];
			int height;		/* it keeps to it (`behaviour` 0x100000) */
		} hovering;
		struct {
			unsigned char pad_388[20];
			int force;		/* how hard it presses; below 163 nothing is pushed */
		} press;
	} as;
	int weapon;			/* +0x3AC: the lowest byte: its kind */
	unsigned char pad_3B0[52];
	short health;			/* +0x3E4: the HUD's health bar */
	short contact_damage;		/* +0x3E6 */
	short unused_attribute_12;	/* nothing reads it */
	short arrival_flag;		/* AT_ARRIVAL_FLAG: the level's flag that is set when it has appeared (the script tportin) */
	short death_flag;		/* +0x3EC: the level's flag its death sets */
	short group;			/* +0x3EE: AT_GROUP */
	int effects;			/* +0x3F0: four sprite records, a byte each */
	int attach_argument;		/* +0x3F4 */
	VECTOR script_vectors[2];	/* +0x3F8: the scripts': gp_vector_turn turns [1] into [0], a press keeps its two sides here,
					   others where they are going */
	unsigned char pad_418[32];
	VECTOR ridden_position;		/* +0x438: of what it rides, last frame */
	SVECTOR ride_offset;		/* +0x448: its place on it */
	SVECTOR ridden_rotation;	/* +0x450 */
	struct PlayerEntity *ridden;	/* +0x458 */
	struct EntityTexture *textures;	/* +0x45C: the textures it holds by name (draw.c) */
	struct EntitySound *sounds;	/* +0x460: the sounds the entity plays (draw.c) */
	int water_height;		/* of the water it stands in, when water_height_given is not 0; else surface_height counts */
	short first_shift_u, first_shift_v;	/* +0x468: what the scripts add to the texture coordinates of the faces marked for it: */
	short second_shift_u, second_shift_v;	/* eyes that blink, lips that move */
	short dead;			/* +0x470: set by entity_tree_mark on the entity and everything below it */
	unsigned char pad_472[4];
	short whole_frames;		/* +0x476: no blending between frames */
	short face_shown;		/* +0x478: shown_face is drawn in place of the model */
	short on_joint;			/* +0x47A: it hangs on a joint of its parent, which sets its matrix */
	short passable;			/* +0x47C: not 0: others go through it (near_entities_collect); scripts set it, and gp_pose_bake to -1 */
	short on_screen;		/* +0x47E: it was drawn this frame */
	short rotate_xyz;		/* +0x480: the order of its rotations: x, y, z in place of y, x, z */
	short culled;			/* +0x482: not drawn; bit 0: only this frame */
	short hidden;			/* +0x484 */
	short ride_frozen;		/* +0x486: what it rides does not carry it */
	short in_view_space;		/* +0x488: its position is relative to the view */
	short water_height_given;	/* nothing sets it to anything but 0 */
	short step_sound;		/* +0x48C */
	unsigned char pad_48E[2];
} PlayerEntity;

#define FAR_BELOW 16777215	/* a height no level reaches (y grows downwards): surface_height where there is no water */

/* as.camera.view: how the camera looks at the player */
#define VIEW_SIDE 0	/* from the player's right */
#define VIEW_BEHIND 1	/* the usual one */
#define VIEW_LEFT 2	/* a little from the left */
#define VIEW_AROUND 3	/* it goes round the player */
#define VIEW_EYES 4	/* what the player sees */
#define VIEW_SWIM 5	/* it turns with the player in all directions */
#define VIEW_HELD 6	/* as VIEW_AROUND, and what is watched keeps its heading */
#define VIEW_TURNED 7	/* as it was turned by hand (held_view) */
#define VIEW_STAYS_2 8	/* as VIEW_STAYS; only a script could ask for it */
#define VIEW_OTHER 9	/* it follows its `other`, not the player */
#define VIEW_HEAD 10	/* from the height of the player's head */
#define VIEW_STAYS 11	/* it only looks: the player falls or dies */

/* as.shot.trail_flags */
#define TRAIL_PIECES 1
#define TRAIL_SPRITES_GO 2	/* the sprites of the shot end */
#define TRAIL_SPRITES_GONE 4	/* and it gives no light */

/* as.item.options */
#define ITEM_STAYS 1	/* a gun that stays when it is empty */
#define ITEM_NO_GUN_SOUND 2
#define ITEM_SILENT 4	/* and no praise */

/* PlayerEntity.flags */
#define ENTITY_ARMOURED 1	/* the plain laser and the gun RAPID do nothing to it */
#define ENTITY_KEEPS_BODY 2	/* it is not burnt to ashes, frozen or torn */
#define ENTITY_WIDE_SHOTS 12	/* a number from 0 to 3: the shots it aimed wide while it was not on the screen */
#define ENTITY_UNMARKED 0x20	/* the player: the bars are not drawn; a seeking shot: nor are the marks on its targets */
#define ENTITY_NO_LEVEL 0x40	/* the level under it is not loaded */
#define ENTITY_DYING 0x80	/* it burns, freezes or falls apart already */
#define ENTITY_SPINS 0x100	/* the player cannot cling to it */
#define ENTITY_SPEAKS 0x200	/* it cries out though it is no enemy */
#define ENTITY_OWN_HIT_SOUND 0x400	/* hits sound as its weapon says */
#define ENTITY_FIRE_HEALS 0x800	/* frozen */
#define ENTITY_NOT_PUT_BACK 0x1000	/* to where it last stood */
#define ENTITY_CHANGED 0x2000	/* the player as a chicken: no menu, no ITEM_GODMODE */
#define ENTITY_NUKE_KILLS 0x4000	/* the nuke kills it at once */
#define ENTITY_SHOTS_MISFIRE 0x8000	/* those of the enemies, while the player has it */
#define ENTITY_NOT_NUKED 0x20000	/* the nuke does nothing to it */
#define ENTITY_CARRIES_NOBODY 0x40000

/* PlayerEntity.contact_kind */
#define KIND_PLAYER 1
#define KIND_ENEMY 2
#define KIND_SHOT 4	/* the player's */
#define KIND_ENEMY_SHOT 8
#define KIND_IGNORED 0x10	/* touching it does nothing */
#define KIND_TRIGGER 0x20	/* not solid; its script is told */
#define KIND_HARMFUL 0x40	/* not solid; it hurts */
#define KIND_MOUNT 0x80	/* what the player rides or has along */
#define KIND_BABE 0x100	/* solid; its script is told */
#define KIND_BLAST 0x200	/* it hurts everybody */
#define KIND_HEAVY 0x400	/* it crushes what lies under it */
#define KIND_TARGET 0x800	/* solid, and it can be shot */
#define KIND_SPENT_SHOT 0x1000	/* it has hit */
#define KIND_LIVE_TARGET 0x4000	/* it hurts, and it can be shot */
#define KIND_ALLY 0x8000	/* what the gun INSTA makes: its script is told which enemy it meets */
#define KIND_SOLID (KIND_TARGET | KIND_HEAVY)
#define KIND_ANY_SHOT (KIND_SPENT_SHOT | KIND_BLAST | KIND_ENEMY_SHOT | KIND_SHOT)
#define KIND_LIVING (KIND_LIVE_TARGET | KIND_TARGET | KIND_ENEMY)	/* what the player can shoot */

/* PlayerEntity.contact_flags; a wall is ahead, left, right or behind as it looks or moves */
#define TOUCH_ENTITY 1	/* it met another entity; nothing asks */
#define TOUCH_HURT 2	/* in this frame */
#define TOUCH_ASIDE 8	/* it was pushed aside */
#define TOUCH_CRUSHED 0x20
#define TOUCH_PAST_X 0x40	/* it stands on that side of what it touches where x is greater */
#define TOUCH_BELOW 0x80	/* it is under what it touches */
#define TOUCH_PAST_Z 0x100	/* as PAST_X */
#define TOUCH_GROUND 0x400	/* it stands on the ground */
#define TOUCH_WALL_AHEAD 0x800
#define TOUCH_WALL_LEFT 0x1000
#define TOUCH_WALL_RIGHT 0x2000
#define TOUCH_WALL_BEHIND 0x4000
#define TOUCH_WALLS 0x7800	/* all four */
#define TOUCH_HURT_NEXT 0x1000000	/* the next frame begins with TOUCH_HURT */

/* PlayerEntity.behaviour: what entity_think_default does for it each frame */
#define ACT_SEE 1	/* does it see the player? */
#define ACT_NEAR 2	/* is the player near, or one of the player's shots? */
#define ACT_PLAYER_NEAR 4	/* is the player near? */
#define ACT_LEDGES 8	/* is it at a ledge, on a slope or on bad ground? */
#define ACT_TURN 0x10	/* the body turns to its target */
#define ACT_AIM 0x20	/* so does the joint it aims with */
#define ACT_LOOK 0x40	/* and the head */
#define ACT_SWIM 0x80	/* is it in the water? */
#define ACT_ANIMATE 0x10000	/* its animation runs, with its shots and sounds */
#define ACT_STAY 0x20000	/* it does not go when it is far away */
#define ACT_STEP_BACK 0x40000	/* it steps back from the ledge, or into the water */
#define ACT_HOVER 0x100000	/* at a height (as.hovering) */
#define ACT_TURN_ALL 0x400000	/* the body turns up and down as well */
#define ACT_ANYBODY_NEAR 0x800000	/* as NEAR, enemies too */

/* PlayerEntity.contacts: what it found */
#define SENSE_SEES 1	/* the player */
#define SENSE_NEAR 2
#define SENSE_PLAYER_NEAR 4
#define SENSE_LEDGE 8	/* at a ledge or on bad ground */
#define SENSE_TURNED 0x10	/* the body looks at its target */
#define SENSE_AIMED 0x20
#define SENSE_LOOKED 0x40
#define SENSE_IN_WATER 0x80
#define SENSE_SEES_NOT 0x100
#define SENSE_NOT_NEAR 0x200
#define SENSE_PLAYER_NOT_NEAR 0x400
#define SENSE_NO_LEDGE 0x800
#define SENSE_TURNS 0x1000	/* the body turns */
#define SENSE_AIMS 0x2000
#define SENSE_LOOKS 0x4000
#define SENSE_OUT_OF_WATER 0x8000
#define SENSE_STEPPED_BACK 0x40000

/* PlayerEntity.probe_mask: what entity_move looks for; 0x20: nothing asks for it */
#define PROBE_WALL 1	/* ahead */
#define PROBE_FLOOR 2	/* and the ceiling */
#define PROBE_ENTITIES 4	/* the function that is given is asked about each */
#define PROBE_RIDE 8	/* what it can ride on */
#define PROBE_KEEP_WALL 0x10	/* the wall it touched last stays (else only the checks that look for one keep it) */
#define PROBE_UNUSED 0x20	/* the player asks for it; nothing looks at it */
#define PROBE_NEAR 0x80	/* the entities near its way as well as the level's faces */
#define PROBE_SIDES 0x200	/* with PROBE_WALL: its four sides in turn */
#define PROBE_RAY 0x1000	/* a wall along its way, up and down as well, half its ray_radius farther than it moves */

/* ---- the game's state ---- */

/* Where the camera stands from the player (camera_mode_set). */
typedef struct CameraMode {
	int pitch;		/* how far up it stands: an angle */
	int heading;		/* from the player's own */
	int height;
	int distance;
} CameraMode;

/* GameState.mode: how the player moves; 1, which nothing sets, is taken as 0 */
#define MODE_FOOT 0
#define MODE_FOOT_2 1	/* as MODE_FOOT; nothing sets it */
#define MODE_WADE 2	/* in shallow water */
#define MODE_RIDE 3	/* with the jet pack or on the vehicle */
#define MODE_SWIM 4
#define MODE_CLING 5	/* the player hangs on an edge */

/* GameState.title_level */
#define TITLE_LEVEL 63		/* the level whose title is shown, from 1 */
#define TITLE_GAME_OVER 0x40	/* "game over" instead */
#define TITLE_SHOWN 0x80
#define TITLE_BEGUN 0x200	/* its script runs */
#define TITLE_UNUSED 0x400	/* asked for, set by nothing */

/* GameState.edge_stopping: does an edge put the player back to its safe place?  Nothing sets it. */
#define EDGES_NEVER_STOP 0
#define EDGES_STOP_WALKING 1	/* only with animation 3, the first steps */
#define EDGES_STOP 2

/* The game's state block (allocated at start-up, reached through MainGameData; 1256 bytes). */
typedef struct GameState {
	ScriptOwner scripts;
	VECTOR view_position;		/* +0x14: the point the world is drawn from */
	VECTOR view_scale;		/* +0x24 */
	SVECTOR camera_distance;	/* +0x34: how far out the camera stands now; it approaches chase_distance_for_camera */
	SVECTOR view_rotation;		/* +0x3C: vy: the rotation the sound direction follows (heading_unit_vector) */
	struct PlayerEntity *entities;	/* +0x44: those without a parent */
	struct PlayerEntity *active_entities;	/* +0x48: all entities; the ambient mix walks them (sound.c) */
	unsigned char pad_04C[4];
	struct ScriptObject *objects;	/* +0x50 */
	struct PlayerEntity *player;
	struct PlayerEntity *camera;	/* the camera's entity */
	unsigned char pad_05C[4];
	int frames;			/* +0x60 */
	int faces_drawn;		/* +0x64: in this frame: main.c sets it to 0, the mesh functions (mesh.c) and DrawBLF add theirs */
	unsigned char pad_068[4];
	short eggs_out;			/* those the player as a chicken has laid, until they hatch or break (chicken_egg_drop) */
	short map_shown;		/* the level whose map is open, from 1; 0: none (map_screen, gp_map_open) */
	int left_x, left_y;	/* the analog sticks, -127..127 (pad.c) */
	int right_x, right_y;
	unsigned char pad_080[4];
	int unused_level_started;	/* InitLevel sets it to 1; nothing reads it */
	int debug_every_frame;		/* not 0: debug_hook in every round of main's loop; nothing sets it */
	unsigned char pad_08C[4];
	int mode;			/* +0x90: how the player moves (MODE_FOOT ...) */
	int frame_step_limit;		/* the fastest the player's animation may run, forwards and backwards */
	int entities_drawn, levels_drawn;	/* 1 from the script GLOBAL: entity_pose_draw and DrawBLF draw */
	int unused_level_bounds;	/* 1 from a level's record of its bounds until DrawBLF has drawn; nothing reads it */
	int draw_distance;		/* +0xA4 */
	int cell_distance;		/* +0xA8: 7000 more: how far the level's cells are read */
	unsigned char pad_0AC[8];
	VECTOR start_position;		/* +0xB4: the middle of a cell of the last level read */
	unsigned char pad_0C4[4];
	SVECTOR light_direction[3];	/* +0xC8: the three light directions, before the view rotation */
	MATRIX light_colour;		/* +0xE0 */
	unsigned char pad_100[12];
	short jointed_faces_drawn, solid_models_drawn;	/* +0x10C: 1 from the script GLOBAL: the faces of models with joints
				   (entity_pose_draw) and of those without (entity_faces_draw) are drawn */
	VECTOR caller_position;		/* +0x110: where the entity is that last called everybody (gp_call_all) */
	short hud_mode;			/* +0x120: written by gp_hud_mode (weapons.c); nothing reads it */
	short error_flag;
	short player_shadow_shown;	/* 0 while water stands above the floor below the player (ground_shadow_draw) */
	unsigned char pad_126[4];
	short touch_events_off;		/* not 0: what the player touches or mounts is not told; nothing sets it */
	short background_red, background_green, background_blue;	/* +0x12C */
	short vram_clear_on_free;	/* set: vram_free clears the video memory it gives back (draw.c) */
	short sky;			/* +0x134: 0: no sky dome */
	short sky_top_red, sky_top_green, sky_top_blue;		/* +0x136 */
	short sky_half_transparent, sky_blend;	/* how the sky dome is drawn, */
	short sky_scroll_shift;			/* how slowly its texture moves, */
	short sky_dome_shown;			/* and whether there is one (sky_dome_draw) */
	short cover_red, cover_green, cover_blue;	/* +0x144: a colour over the whole picture (menu_overlay_draw), */
	short cover_blend, cover_shown;		/* the blending that is set behind it, and whether it is shown */
	short camera_under_water;	/* set by game_tick: the faces of the level waver (blf_emit_g3_far) */
	unsigned char pad_150[4];
	short unused_level_value, unused_level_value_2;	/* +0x154: two records of the level's file; nothing reads them */
	unsigned char pad_158[2];
	short cover_hidden;		/* set: the colour over the picture is not drawn */
	short babes_freed, babes_left;	/* +0x15C: babes_and_enemies_count */
	short enemies_killed, enemies_left;
	short menu_active;	/* +0x164: a menu, the map or a level's title is open: both pads drive player 1, and the sounds and
				   effects of the game wait */
	short quiet_flag;
	int continues;			/* how often the game may still go on after the last life */
	unsigned char pad_16C[2];
	short title_level;		/* +0x16E: TITLE_LEVEL ... */
	int ticks;			/* +0x170: game ticks: spawn times count in them */
	short flash;			/* the strength of a white flash over the picture, 0: none */
	short pointers_unchecked;	/* +0x176: gp_thread_run does not test the pointers scripts use */
	int primitive_limit_off;	/* not 0: cells are drawn though little room is left for primitives; nothing sets it */
	unsigned char pad_17C[4];
	int every_cell_drawn;		/* not 0: DrawBLF draws every loaded cell around the player, near ones as if they were far,
					   and asks for no new ones; nothing sets it */
	int level_number;		/* +0x184 */
	unsigned char pad_188[12];
	int level_changes_on;		/* 1 from main: levels are loaded and given back on the way (CheckForRemoveableLevels) */
	unsigned char pad_198[40];
	int background, last_background;	/* +0x1C0: numbers of the pictures behind the level */
	int unused_level_word;		/* InitLevel sets it to 0; nothing reads it */
	unsigned char pad_1CC[20];
	int backdrop_column;		/* added to the column the picture behind the level starts with; nothing sets it */
	int view_slope;			/* 260 from the script GLOBAL: cells farther to the side than this * depth / 256 are not seen */
	unsigned char pad_1E8[4];
	int edge_return_off;		/* not 0: at an edge the player is not put back to its safe place; nothing sets it */
	VECTOR restart_position;	/* +0x1F0: where the player starts again */
	unsigned char pad_200[32];
	int start_headings[3];	/* +0x220 */
	unsigned char pad_22C[8];
	int wave_height;		/* of the levels' water (blf_wave_table_init) */
	unsigned char pad_238[4];
	int sound_fade_distance;	/* the distance at which a sound fades out; 3800 when 0 (sound_distance_volume) */
	unsigned char pad_240[20];
	int unused_face_limit;		/* 6000 from the script GLOBAL; entity_faces_draw sets it higher for a while; nothing reads it */
	int sound_mix_off;		/* not 0: DrawBLF does not run sound_mix_tick */
	unsigned char pad_25C[4];
	int next_level;	/* +0x260: the level to go to next, -1: none, -2: the front end, -3: the front end, the game is won,
				   -4: this level again; 999: the front end runs already */
	unsigned char pad_264[44];
	int near_range;	/* a source nearer than this is at its loudest */
	int far_range;	/* a source farther than this is not heard */
	int falloff;	/* 100 / this is one source's loudest */
	unsigned char pad_29C[24];
	int history_now;	/* the pad's buttons, kept for the next frame */
	int history_previous;
	int history_hold;
	unsigned char pad_2C0[16];
	int flying_allowed;		/* not 0: both second shoulder buttons lift the player; nothing sets it */
	unsigned char pad_2D4[12];
	int next_level_joins;		/* 1: the next level is loaded beside this one, which stays (dialogue line 1000) */
	int level_to_unload;		/* +0x2E4: -1: none (CheckForRemoveableLevels) */
	unsigned char pad_2E8[4];
	int wanted_red, wanted_green, wanted_blue;	/* +0x2EC: what level_environment_tick moves the background to */
	int wanted_distance;		/* +0x2F8: and draw_distance */
	int backdrop_brightness, wanted_brightness;	/* +0x2FC */
	unsigned char pad_304[4];
	int debug_sound_mix;		/* not 0: debug_hook in every sound_mix_tick; nothing sets it */
	int distance_step;		/* what draw_distance changes by in a frame on its way to wanted_distance */
	int level_file_ready;		/* 1: the .NMC file of the level asked for last is read */
	unsigned char pad_314[4];
	int both_levels_kept;		/* not 0: of two loaded levels none is given back (script EPODROP) */
	int safe_return_off;		/* not 0: an entity outside the levels is not put back to its safe place (scripts BROBOT, VORTEXO) */
	int test_entities;		/* +0x320: set: everything spawns, driven by the script SPNTEST */
	unsigned char pad_324[4];
	int player_locked;	/* +0x328: the player's pad is ignored; while it is set the read queue also waits for a busy drive */
	struct {
		int x, y, z;
		int used;
	} safe_places[16];		/* +0x32C: where the player last stood (player_safe_place_keep) */
	int safe_place;			/* +0x42C: the next to write */
	unsigned char babes[64];	/* +0x430: 1: freed; by number */
	int spawn_flags_ignored;	/* not 0: spawns do not wait for the level flag they name; nothing sets it */
	int level_over;			/* 1: the level is left or the game is over: nothing hurts the player, no fall kills it */
	int fall_forgiven;		/* 1: the height of this fall does not count (player_motion_tick) */
	unsigned char pad_47C[4];
	int player_undressed;		/* 1: Blasto wears the model BLASNUD, as the script BABEDOR gives it for all babes */
	int camera_above_water;
	struct LevelNode *level;	/* +0x488: the one the player is in */
	int debug_flags;		/* 8: debug_hook when cell_face_find gets no level; nothing sets them */
	int edge_stopping;		/* EDGES_NEVER_STOP ... */
	CameraMode wanted_camera;	/* +0x494 */
	CameraMode camera_mode;		/* +0x4A4 */
	int camera_speeds[4];		/* +0x4B4: how fast it follows (camera_speeds_set) */
	int camera_takes_heading;	/* not 0: the camera takes the heading of the one it watches, not the aim's; nothing sets it */
	int unused_start_value, unused_start_value_2, unused_start_value_3, unused_start_value_4;	/* +0x4C8: set by player_start;
					   nothing reads them */
	int camera_return_on;		/* 2 from player_start: a camera that stays at the same wall goes back to its safe place */
	unsigned char pad_4DC[2];
	short contact_damage_on;	/* +0x4DE */
	short player_invulnerable;	/* +0x4E0: not 0: nothing hurts the player (2 from the scripts); 1 also turns music channel 5 on */
	short lives;			/* +0x4E2: shown by the HUD when not negative */
	short second_meter_value;	/* +0x4E4: the HUD's second meter */
	unsigned char pad_4E6[2];
} GameState;

/* ---- sprites ---- */

/* One effect template (hud.c): what effect_spawn copies into a sprite record. */
typedef struct SpriteEffect {
	unsigned char width, height;	/* +0x00 */
	unsigned char scale_x, scale_y;	/* +0x02: how large it is drawn */
	short fade_rate;		/* +0x04 */
	short fade_time;		/* +0x06: frames a fade in or out lasts */
	short frame_rate;		/* +0x08: frames per animation step, 0 = every frame */
	short wobble;			/* +0x0A */
	char *texture;			/* +0x0C texture name */
	unsigned int flags;		/* +0x10 */
} SpriteEffect;

/* SpriteEffect.flags */
#define EFFECT_TRANSPARENT 1		/* half transparent */
#define EFFECT_STANDS 2			/* on its place; else the place is its middle */
#define EFFECT_HANGS 4			/* down from its place */
#define EFFECT_DIAMOND 8		/* drawn standing on one corner */
#define EFFECT_GOES 0x10		/* its record is freed when it has run or faded, or is out of range */
#define EFFECT_PULSES 0x20		/* fades out and in again */
#define EFFECT_TURNS 0x40		/* by `wobble` each frame */
#define EFFECT_FADES_AT_END 0x100	/* after its last picture */
#define EFFECT_ONCE 0x200		/* its pictures run once; else they begin again */
#define EFFECT_TURNED_BY_PLACE 0x400	/* by its place on the screen */
#define EFFECT_FADES 0x800		/* from the start */
#define EFFECT_DARKENS 0x1000		/* subtracted from what is behind it */

/* A 56-byte node of the sprite list (sprite_node_new): a screen rectangle with a colour and a texture name
   (hud.c draws the list). */
typedef struct SpriteNode {
	short x, y;			/* +0x00 */
	short width, height;		/* +0x04 */
	unsigned char r, g, b, pad_0b;	/* +0x08 */
	short depth;			/* +0x0C ordering-table slot (low 11 bits) */
	short angle;			/* +0x0E */
	short half_width;		/* +0x10 */
	short half_height;		/* +0x12 */
	int flags;			/* +0x14 */
	short rows, columns;		/* +0x18: of the pictures in its texture; 0: one picture */
	short frame;			/* +0x1C */
	short unused_minus_one;		/* +0x1E: -1 from two of FRONTEND's files; nothing reads it */
	unsigned char u_start, v_start;	/* +0x20 */
	unsigned char u_end, v_end;	/* +0x22 */
	char name[12];			/* +0x24 */
	int pad_30;
	struct SpriteNode *next;	/* +0x34 */
} SpriteNode;

/* SpriteNode.flags */
#define NODE_ADDS_QUARTER 1	/* how it is blended with what is behind it; none of the four: not at all */
#define NODE_HALF 2
#define NODE_ADDS 4
#define NODE_SUBTRACTS 8
#define NODE_BLENDS (NODE_ADDS_QUARTER | NODE_HALF | NODE_ADDS | NODE_SUBTRACTS)
#define NODE_HIDDEN 0x10	/* it is not drawn */
#define NODE_UNUSED 0x20	/* set with it for some pictures of the menus; nothing asks for it */
#define NODE_TURNED 0x40	/* by `angle`, about its middle */

/* One of the 62 sprite records (72 bytes each) in active_sprite_slots. */
typedef struct SpriteRecord {
	int x, y, z;		/* +0x00 */
	u_long flags;		/* +0x0C */
	u_short phase_frames;	/* +0x10: how long it has been fading or waiting for its texture */
	short wobble_phase;	/* +0x12: the wobble's running angle */
	union {
		u_long word;
		struct {
			u_long value : 16;
			int scale : 10;		/* bits 16..25: also the sprite's depth bias */
			int tag : 6;		/* bits 26..31: counts re-uses of the slot */
		} bits;
	} state;		/* +0x14 */
	short frame_width;	/* +0x18 */
	short frame_height;	/* +0x1A */
	u_char type;		/* +0x1C */
	u_char u_offset;		/* +0x1D */
	u_char v_offset;		/* +0x1E */
	u_char frame_row;
	u_char frame_column;
	u_char red, green, blue;	/* +0x21 */
	PlayerEntity *owner;	/* +0x24: 0: it belongs to nobody */
	SVECTOR corners[4];	/* +0x28: the corners of a sprite that lies between them (sprite_record_corner_place);
				   a drawn sprite keeps its texture page in corners[0].pad, its palette in corners[1].pad
				   and its frame scale in corners[2].pad and corners[3].pad */
} SpriteRecord;

/* SpriteRecord.flags */
#define SPRITE_ENDS 1			/* the next frame frees it */
#define SPRITE_FREED 2			/* this frame does */
#define SPRITE_FADES_IN 8
#define SPRITE_FADES_OUT 0x10
#define SPRITE_FAR 0x80			/* darkened by the distance; nothing asks for it */
#define SPRITE_FROZEN 0x100		/* it neither fades nor changes its picture */
#define SPRITE_BY_CORNERS 0x200		/* it lies between its four corners, as a shadow on the floor */
#define SPRITE_HIDDEN 0x400
#define SPRITE_NO_TEXTURE 0x800		/* the texture is not loaded yet */
#define SPRITE_LAST_PICTURE 0x2000	/* its pictures have run */

/* ---- the menu's pictures and text ---- */

/* One character of a font: where it sits in the font's picture and how big it is. */
typedef struct {
    unsigned char u, v, width, height;
} MenuGlyph;

/* A menu picture's texture, registered in a menu slot; a font adds its metrics and glyph table. */
typedef struct {
    TextureNode *node;      /* the shared texture, or 0 */
    unsigned char slot;     /* the menu slot it is registered in */
    signed char clut_slot;  /* the palette line taken for this picture, or -1 */
    unsigned short tpage;
    unsigned short clut;
    unsigned short u;
    unsigned short v;
    short width;            /* advance of every character of a fixed-width font */
    unsigned short height;  /* line height */
    short space_width;
    short base_width;       /* added to a glyph's own width */
    short first_char;
    short glyph_count;      /* characters in the table */
    unsigned short red, green, blue;
    MenuGlyph glyph[0];     /* from first_char on */
} MenuObject;

/* ---- the memory card, and what one program hands to the next ---- */

/* What the last probe found in a card slot (card_file.c). */
typedef struct {
    signed char state;
    signed char free_blocks;
    signed char status;    /* 1: usable, -4: unformatted, -3/-2: bad or missing */
    char file_count;
} CardProbe;

#define END_OF_FILES 0xAAAAA	/* the size of the entry behind the last file (card_file_scan) */

/* One save slot's file name and the game area it belongs to (save_slot_names). */
struct SaveName {
    char name[16];
    unsigned char area;
};

/* memory_card_shell's `mode` */
#define CARD_TO_LOAD 0
#define CARD_TO_SAVE 1

/* 0x800100B2: the analog flip setting */
#define mailbox_analog_flip (*(short *)0x800100B2)

/* boot_mailbox.cheats; the scripts keep 0x400 to 0x1000 there for what the player has reached */
#define CHEAT_SMALL 0x1	/* the player is a quarter as large (the scripts newborn, pwrdown) */
#define CHEAT_THIRD_LASER 0x4	/* in the third colour */
#define CHEAT_LASER_FULL 0x40	/* every shot is fully charged */
#define CHEAT_BEST_HEALTH 0x80	/* any health gives all there is */
#define CHEAT_AIR 0x100	/* it never runs out (dive) */
#define CHEAT_OTHER_BODY 0x200	/* the model BLASBLK */
#define CHEAT_MORE_GUNS 0x2000	/* the laser at once; an empty gun gives the next one */
#define CHEAT_PICTURE_STAYS 0x4000	/* the last picture shines through */
#define CHEAT_WATER 0x8000	/* under water looks as above it, and the other way round */
#define CHEAT_SEE_THROUGH 0x10000	/* every face */
/* The block the programs hand to each other at 0x80010000. */
struct boot_mailbox {
	unsigned char pad_0[4];
	int demos_shown;	/* the next one is of another level */
	int attract_mode;	/* 0x08: non-zero while the attract demo runs */
	unsigned char pad_C[12];
	int group1_volume;	/* 0x18: the sound volumes and mode, saved with the game */
	int group0_volume;
	int group2_volume;	/* XA */
	int voice_level;
	int audio_mode;		/* 0x28 */
	int auto_save;	/* 0x2C: non-zero: the card screen saves without asking */
	unsigned char table[12];	/* 0x30: the button bindings */
	unsigned char pad_3C[36];
	int save_loaded;	/* 0x60: 1 once a saved game has been loaded; cleared at start-up */
	int save_record;	/* 0x64: the memory-card record the game was loaded from */
	int analog_ranges[2][4];	/* 0x68: per stick: x min, x max, y min, y max, from the calibration screen */
	int calibration_centre[4];	/* 0x88: the stick readings when calibration ended */
	int calibration_axes[4];	/* 0x98: the same four readings, stored one by one */
	unsigned int boot_once;	/* 0xA8: set after the first-boot sequence has run */
	short last_level;	/* 0xAC */
	short hub_entry_kept;	/* 0xAE: 0: menu_tick puts the way back to the hub into the pause menu or takes it out; nothing sets it */
	short ending;		/* 0xB0: the ending number of the loaded or saved game */
	short analog_flip;	/* 0xB2: the controller screen's analog flip */
	short ending_earned;	/* 0xB4 */
	short hub_return_open;	/* 0xB6: 1 once FORT1's boss is dead: the pause menu offers the way back to the hub */
	unsigned int cheats;	/* 0xB8: CHEAT_SMALL ... */
	unsigned int once_flags;	/* 0xBC: a bit for each thing the scripts do once (gp_once_flag_set); cleared at start-up */
	unsigned char pad_C0[64];
	unsigned char saved_game[0];	/* 0x100: the saved game loaded from the memory card */
};

#define mailbox ((struct boot_mailbox *)0x80010000)

#define attract_mode_flag (mailbox->attract_mode)
#define mailbox_ending (mailbox->ending)

/* ---- the pads, and the room for primitives ---- */

/* Pad button words (pad.c). */
struct PadWord {
	int buttons;
};

/* what pad_type_get answers */
#define PAD_NONE 0
#define PAD_MOUSE 1
#define PAD_DIGITAL 2
#define PAD_ANALOG 3
#define PAD_ANALOG_2 4	/* another analog controller, with its buttons in other places; pad_type_get never answers it */

/* The two primitive buffers split the RAM from this address up to the program image; in the game the last 1,920 bytes of the
   second hold vertex_depths and vertex_fog (blasto/scratchpad.asm). */
#define PRIMITIVE_AREA ((int)0x80010100)
/* the start of the program in memory; no header declares it */
extern char _text_obj[];

/* ---- the heap, and what stops the game (heap.c) ---- */

/* Makes the heap area one free block of `size` bytes. */
void heap_free_list_init(struct FreeBlock *heap, int size);
/* A block of `size` bytes (from the largest free block when `from_largest` is set), zeroed when `clear` is set; 0 when there is none. */
void *heap_allocate_clear(int size, int from_largest, int clear);
/* A zeroed block for `count` items of `size` bytes. */
void *heap_allocate_array(int count, int size);
/* Releases a block unless the pointer is null. */
void heap_free_if_set(void *block);
int heap_free_total(void);
int heap_free_largest(void);
/* Moves a block of the heap towards its start; up to four pointers to it are corrected.  1: it moved.  No prototype: it takes the
   addresses of pointers of every kind. */
int memory_block_relocate();
void memory_copy(void *destination, void *source, int length);
extern int heap_unused_word;	/* set around one of bof_load's allocations; nothing reads it */
extern LevelPassage level_link_map[50];	/* the passages between the levels; the front end has none */
/* Stop the game with a fatal error message.  Unprototyped: its callers pass one message, a message with three more values (audio.c)
   or nothing. */
void error_report();
/* Format a debug message unless the game is in quiet mode; the print is stubbed out. */
void debug_message(char *message);
void debug_hook(void);	/* empty: called where a check fails or an error report is formatted */

/* ---- the catalogue of BLASTO.DAT (lfs.c) ---- */

extern OpenFile *DatFile;	/* BLASTO.DAT */
void game_files_open(void);	/* loads BLASTO.LFS and opens BLASTO.DAT */
/* The catalogue entry of a "DIR\...\FILE" path; the path is upper-cased in place. */
LfsEntry *lfs_resolve_path(char *path);
int lfs_file_size(char *path);
int lfs_dat_offset(char *path);	/* where the file begins in BLASTO.DAT */
char *lfs_next_sibling(char *path);
char *lfs_extension(char *path);
char *lfs_file_base_name(char *path);

/* ---- the CD: files, the read queue and the calls of each frame (cd.c) ---- */

extern GameState *MainGameData;	/* the game's state block */
void cd_drive_reset(void);
/* Opens a file of BLASTO.LFS, or a file on the CD; the three mode arguments are not read. */
OpenFile *cd_file_open(char *path, int mode1, int mode2, int mode3);
void file_close(OpenFile **handle);
int file_handle_size(OpenFile *file);
int file_get_size(char *path);	/* 0 when it cannot be opened */
int cd_path_to_sector(char *path);	/* where a CD file starts, 0 when it is not there */
char *file_lookup(char *name, char *extension);	/* "name.extension", in a buffer of its own */
/* Reads a whole open file and waits for it. */
void Read(OpenFile *file, void *destination, int size);
/* Loads a whole file into a block of its own, which the caller frees; file_load_size is its size, 0 when it failed. */
unsigned long *file_load(char *path);
extern int file_load_size;
/* The same into a buffer that the next call frees; a null path only frees it. */
void *file_load2(char *path);
/* The same to this place. */
void *file_load_whole(char *path, void *destination);
/* The beginning of a file in a heap block that is kept until the next call; without a path only that one is freed. */
void *file_load_span(char *path, int size);
/* Reading in the background: a part of an open file, or a whole one by its path. */
int file_read_span_in_background(OpenFile *file, int offset, int size, CdRequestDone callback, CdRequestPoll poll, int argument,
                         unsigned char *destination, CdRequestDone done_callback, int priority, const char *source_file, int line,
                         int auto_close, int pad);
void file_read_whole_in_background(char *path, void (*callback)(), int argument, int unused, char *source_file, int line,
                  int pad, u_char *destination, int user_word);
void file_load_in_background(char *path, CdRequestDone callback, u_long argument, u_long size);
int front_end_file_load();
extern CdRequest *cd_queue_head;	/* requests are served from here */
extern HandlePool *cd_request_pool;	/* the requests to the disc */
extern HandlePool *read_copy_pool;	/* what the reads in the background need, 24 bytes each */
extern HandlePool *open_files;	/* the files that are open */
extern int open_file_count;
extern u_long request_serial_number;	/* the next request's serial number */
/* Run the CD queue one step.  Every caller passes 0; the function does not read it. */
void cd_queue_pump(int unused_argument);
/* 1 when the read queue is empty.  No prototype: its callers pass three arguments it does not read. */
int cd_queue_empty();
int cd_queue_busy(void);	/* 1 while a queued read still has a destination to fill */
void cd_queue_service(void);	/* empty: called once a frame and inside the wait loops */
/* Claim a per-frame callback slot. */
void frame_callback_add(void *callback, int argument, void *context);
int frame_callbacks_run(void);	/* runs every live one once; returns how many ran */
int frame_callback_count(void);
/* Runs the frame callbacks and the read queue until both are idle.  No prototype: its callers pass a file, a line and a reason,
   which it does not read. */
void loader_run_until_idle();
extern int spawn_load_gate;	/* the loads of spawned objects under way */
extern int object_load_frame;	/* the game frame of the last object load; nothing reads it */

/* ---- the next program (exec.c), and the end of this one (shutdown.c) ---- */

int exec_program(char *name);	/* hands `name` to the next program through the mailbox and runs it by BOOTUP */
void game_shutdown(void);

/* ---- the two pictures (screen.c) ---- */

void render_init(int width, int height);
void render_reinit(int width, int height);
void frame_present(u_long *ot);	/* shows the finished picture and changes the two over */
void frame_show_and_swap(u_long *ot);	/* the same */
extern int drawn_buffer;	/* which of the two is drawn now */
extern DRAWENV frame_draw_environment_table[2];	/* one for each of the two */
extern DISPENV frame_display_settings_table[2];
extern u_long *FrameOt;	/* the current ordering table */
extern unsigned int NextPrimitive;	/* the next free byte of the frame's primitive area */

/* ---- textures, video memory, pools, and what an entity holds (draw.c) ---- */

HandlePool *pool_create(int stride, int count);
void *handle_pool_allocate(HandlePool *pool);
void handle_pool_free(HandlePool *pool, void *record);
/* Walk the TIM images of a block, as LIBGPU's OpenTIM and ReadTIM do. */
int tim_stream_set(unsigned long *data);
TIM_IMAGE *tim_stream_next(TIM_IMAGE *image);
/* Upload the TIM at `data` and say where it went. */
TextureImage *tim_parse_upload(unsigned long *data);
/* The loaded texture of this name, uploading the TIM at `data` if it is new; texture_request loads its TIM from the CD. */
TextureNode *tim_to_vram(char *name, u_long *data);
TextureNode *texture_request(char *name);
TextureNode *texture_node_lookup(char *name);
void texture_node_release(TextureNode *node);
TextureImage *texture_node_find(char *name);	/* its picture; 0: not there (yet) */
void texture_upload_step(void);
void texture_list_free(EntityTexture *texture, HandlePool *pool);
extern HandlePool *TextureNodes;	/* the pool of the textures */
/* Video memory: room for textures and for palettes. */
void vram_allocator_init(void);
int vram_allocate(int width, int height, TextureImage *image);
void vram_free(short level, short byte, u_char bit);
extern u_char vram_page_state_array[172];	/* which parts of the video memory's pages are taken */
void vram_unfinished_hook(void);
int clut_allocate_16_colours(void);
int clut_allocate_256_colours(void);
void clut_free_slot(int id);
void clut_slot_release(int slot);
int entity_texture_add(PlayerEntity *entity, char *name);
extern HandlePool *entity_sound_pool, *entity_texture_pool;
EntitySound *entity_sound_attach(EntitySound **list, int bank, int sound, int key);
void entity_sound_remove(EntitySound **list, EntitySound *node);
EntitySound *sound_list_find(EntitySound *list, int key);
void entity_sounds_stop(EntitySound **list);
void entity_sounds_tick(PlayerEntity *entity);
extern Model *named_node_list;	/* the loaded models */
Model *named_node_lookup(char *name);
long entity_info_number(PlayerEntity *entity);	/* the number in the text of its model's name */
void light_matrix_load(PlayerEntity *entity, MATRIX *source_matrix, int set_matrix);
extern MATRIX shared_light_direction_matrix, lighting_colour_matrix;	/* where the three lights come from, and their colours */
extern int face_sizes[20];	/* how long a face of each kind is in a model's file */
extern u_char model_face_codes[20];
extern int solid_face_header_offsets[20];
void mask_primitives_add(void);
/* The loading picture: the callback of the vertical blank slides the logo pictures in. */
void vsync_overlay_callback(void);
void draw_state_flag_clear(void);
extern int loading_picture_shown, loading_screen_ready;
extern int loading_animation_frame;
extern int ticks_since_frame;	/* the picture times since the last frame was shown */

/* ---- vectors, and places on the screen (vector.c) ---- */

int vector_scale_to(VECTOR *vector, int length);
int vector_length_squared(VECTOR *vector);
int vector_normalize(VECTOR *vector, VECTOR *normalized);
void vector_difference(VECTOR *from, VECTOR *to, VECTOR *difference);
/* The x and z of a unit vector turned by the view's heading. */
void heading_unit_vector(int *x, int *z);
/* The angle in degrees (0 to 360) of a place in the world as the camera sees it, for a sound's pan. */
int position_to_pan(int x, int y, int z);
/* Turns a place in the world, with an offset or 0, into one on the screen; returns half its depth. */
int world_to_screen(VECTOR *position, SVECTOR *offset, long *screen);
/* Projects a quad's corners into `polygon` and returns a depth. */
int quad_project(POLY_G4 *polygon, SVECTOR *vertices, short use_nearest);
int quad_project_second(POLY_G4 *polygon, SVECTOR *vertices, short use_nearest);
/* Sets a textured quad's texture corners to a width x height box from its first corner. */
void primitive_uv_box(POLY_FT4 *primitive, int width, int height);

/* ---- the table of cosines (cosine.c), and the emitters (emitter.c) ---- */

void cosine_table_build(void);
extern signed char cosines_array[256];	/* filled by cosine_table_build */
/* Starts an emitter of `type` at `position` with `count` particles at `scale`; its slot, 0 when none is free. */
short sprite_spawn(u_long type, VECTOR *position, int count, int scale);
void emitter_colour_set(int slot, int red, int green, int blue);
void sprite_bank_draw(MATRIX *view);
void emitters_free_all(void);

/* ---- the sprites, and what the screen shows of the player (hud.c) ---- */

int effect_spawn(int type, VECTOR *position, PlayerEntity *owner);
void sprite_frame_draw(MATRIX *view);
void sprite_bank_release(void);
/* A record by its handle.  The first two are declared as they are defined, without their parameters' types. */
SpriteRecord *sprite_record_live();
int sprite_record_corner_place();
int sprite_record_hide(int on, int index);
int sprite_records_hide(int on, int indices);
void sprite_record_end(int index);
void sprite_records_end(int indices);
VECTOR *sprite_record_position(int index);
int sprite_record_position_set(int index, VECTOR *position);
int sprite_record_scale_set(int index, int scale);
int sprite_effect_size(int index);
int sprite_effect_rescale(int index, int scale);
short sprite_colour_set_by_handle(int handle, int red, int green, int blue);
short sprite_colour_get_by_handle(int handle, int *red, int *green, int *blue);
void quad_texture_corners_set(SpriteRecord *record, POLY_FT4 *primitive);
/* The list of sprites of a screen: a new one with the named texture stands at its head; 0 when there is no room. */
SpriteNode *sprite_node_new(char *name);
int sprite_node_free_value(SpriteNode *node);
void sprite_list_draw(void);
void sprite_list_free(void);
void death_effect_emit(PlayerEntity *entity, int kind);
void shadow_effect_update(PlayerEntity *entity);
void hud_meter3_tick(int value);
extern int hud_bars_pinned;	/* 1: the bars of the health always show */
extern int health_bar_timer;	/* frames the bar of the player's health stays on the screen */
extern MATRIX main_view_matrix;	/* how the camera stands */

/* ---- the sound system (audio.c) ---- */

int audio_init(u_long enable);
void audio_init_enabled(void);	/* with the sound on */
void audio_mode_set(int mode);	/* 1: stereo, else mono */
int sound_mode_get(void);
void audio_volume_set(int group, short volume);
int group_volume_get(int group);
void volume_pan_calculate(short volume, short pan, short *left, short *right, short group);
void audio_command_tick(void);
/* Turns a bank header and its sound data into a loaded bank; with a length, or part by part: the bank once its whole body is in, else 0. */
SoundBank *vh_load(SoundBank *vh, unsigned char *vb);
SoundBank *vh_load_bank(SoundBank *bank, u_char *body, int length);
SoundBank *vab_body_upload(SoundBank *bank, u_char *body, u_long length);
/* Sets the function called, with two arguments, once the VAB upload in progress is done. */
void vab_done_callback_set(void (*callback)(), int first, int second);
void banks_link(short type, short depth);	/* links the loaded sound banks together and sets the reverb */
void bank_fix_reset(SoundBank *bank);
void bank_close(SoundBank *bank);
/* A sound of a loaded bank; sound_play gives -1 when the bank is not loaded. */
int sound_play(int bank, short sound, short volume, short pan);
void sound_stop(int bank, int sound);
void sound_volume_set(int bank, int sound, int volume, int duration, short mode);
short sound_volume_get(int bank, short sound, short mode);
int GetSoundVol(SoundBank *bank, short id, short mode);
void sound_pan_set(int bank, int sound, int pan, int direction, int duration);
void sound_note_set(int bank, short sound, short note, short duration, short mode);
short sound_note_get(int bank, short sound, short mode);
void sound_effects_pause(int paused);
/* The music: opens a sequence with its bank's VAB in a free slot (-1 when it cannot), and closes it. */
int music_sequence_open(struct MusicSeq *sequence);
void seq_close(struct MusicSeq *sequence);
void music_play(SoundBank *bank, short id, short volume, short pan);
void music_stop(void);
void music_pause_resume(int stopped);
void music_volume_set(SoundBank *bank, short id, short volume, short duration, short mode);
/* Starts line `id` of the loaded XA table `name`; 0 when it does not start. */
XaTable *xa_header_register(XaTable *header);
int xa_play(int name, short id, short volume, short pan, short repeat, int options);
int xa_table_line_play_by_name(int name, short id, short volume, short pan, short repeat, int options, int callback);
void cd_audio_fade_out(int duration);	/* over so many ticks */
int cd_volume_fade_end(void);
void sound_command_state_set(int callback, int position, int argument);
void reverb_on(void);
void reverb_off(void);
void reverb_set(short type, short depth);	/* type -1: off */

/* ---- the sounds of the levels, speech and music (sound.c) ---- */

extern LevelBanks level_sound_banks[22];
extern SoundState sound_state;
void sound_level_init_by_name();	/* a level's name, which the function only passes on and does not name */
int level_enemy_bank(void);	/* the banks of the level's enemies and of the sounds every level has: the menus', the steps */
int level_common_bank(void);
extern HandlePool *EffectHeadPool;	/* the heads of the sound banks of effects */
extern HandlePool *musicHeap;	/* and of music */
int effect_bank_header_maximum_size(void);
int music_bank_header_maximum_size(void);
void music_buffer_allocate(void);
void music_load(char *name);
void music_load_and_play(char *name);
void music_dim(int volume);
extern SoundBank *level_music;	/* the bank of the music */
extern int music_level;
void audio_stream_wait(void);	/* until no sound data is loading or streaming */
void sound_mix_tick(void);
/* A sound where a thing stands: its volume by the distance, adjusted by `adjust` percent; its pan; its note by how fast it comes or goes. */
void sound_3d_apply(PlayerEntity *source, int bank, int id, int adjust);
short entity_3d_sound_apply(PlayerEntity *entity, int bank, int sound);
void sound_volume_at_distance(int distance_squared, int bank, int id, int adjust);
void sound_doppler(PlayerEntity *source, int bank, int id, int adjust);
void sound_volume_at_position(int x, int y, int z, int bank, int id);
void sound_pan_at_position(int x, int y, int z, int bank, int id);
/* Picks one of `variant_count` variants that `mask` does not mark yet. */
int sound_variant_pick(int variant_count, u_long *mask, int excluded);
void sound_effect_random(int odds, int bank, short *sound_ids, int variant_count, u_long *played_mask, u_long excluded_variant,
			 int forced);
void sound_effect_random_3d(int odds, int bank, short *sound_ids, int variant_count,
			    u_long *played_mask, u_long excluded_variant, int x, int y, int z);
int sound_voice_play(int odds, int bank, short *sound_ids, int variant_count, u_long *played_mask, u_long excluded_variant,
		     int forced, int scripted, int x, int y, int z, int volume, int options);
extern int voice_playing;
extern int current_voice_level;	/* how loud the voices are */
int footstep_sound_play(PlayerEntity *entity, int bank, int step);
void blip_play(void);
void blip_random_play(void);	/* one of eight */
extern int audible_source_count, other_source_count;	/* how many enemies, and how many other things, are heard */

/* ---- the marks of the music (sound_gp.c) ---- */

int sequence_mark_callback(short sep, short channel, short mark);	/* the SEQ mark callback */
int mark_variable_get(int number);
void mark_variable_set(int number, short value);
int music_state_value_get(void);	/* the low byte: the current mark */
void music_state_value_set(int value);
void seq_mark_reset(void);	/* clears the music's sequence marks */
void mark_sound_volume_pan_set(short volume, short pan);
void muted_voices_clear(void);	/* clears the muted-voice masks of the first 16 channels */
int seq_rule_count_get(int rule);
void sequence_rule_values_set(int rule, int slot, int first, int second, int third);
void sequence_rule_values_get(int rule, int slot, int *first, int *second, int *third);

/* ---- speech and music from the CD (xa.c) ---- */

void xa_stream_init(void);
void xa_enqueue(u_long sector, u_long channel, int queue_only, u_long callback);
void xa_stop(void);	/* stops the clip, mutes the CD and empties the queue */
void xa_stream_stop(void);
int xa_status_get(void);	/* sectors played of the clip */
int xa_streaming_get(void);
int cd_busy_get(void);

/* ---- the buttons as the player has set them, and filling memory (pad_remap.c) ---- */

void pad_remap_build(void);	/* which button stands for which, by the player's settings */
extern u_char joypad_button_map[792];	/* which button of a pad does what */
extern u_short buttons_of_each_direction[8];	/* the bits of the direction buttons for each of eight directions */
void memory_fill(void *destination, int value, int size);

/* ---- the memory card (card_file.c, sjis.c) ---- */

/* The events of the card, the DONGLE sample's functions. */
void InitializeCardAndEvents(void);
void DeInitializeCardAndEvents(void);
/* Declared without parameters: some callers leave the channel out, and it works because their own caller has given it. */
short card_info();
CardProbe *card_channel_probe();
int card_info_other_port(int channel);
void card_clear(int channel);
int memory_card_format(int channel);
int file_read_raw(char *name, void *buffer, int size, int channel);
int file_write_raw();	/* without its parameters: the delete screen gives the port in place of the file */
int file_read_sector(char *name, int channel, u_char *buffer);	/* its first 512 bytes */
/* 1 when it worked, -5 when not.  Unprototyped: one caller (cardai.c) passes only the port. */
short card_file_delete();
extern struct DIRENTRY save_menu_game_files[16];	/* the files on the card */
/* The card file's title frame: a picture with its palette from a TIM file, and the title in Shift-JIS. */
void tim_header_load(unsigned char *record, char *path);
void asc2kanji(u_char *ascii_text, u_char *kanji_text);
int sjis_string_convert(u_short *source, u_char *destination);	/* up to 32 characters to ASCII; 1 when any was found */

/* ---- $gp for the functions an interrupt calls (global_pointer.c) ---- */

int save_global_pointer(void);	/* keeps the program's $gp at the start */
void restore_global_pointer(void);	/* and sets it again at the start of such a function */

/* ---- what the files above take from those each program has for itself ---- */

/* the buttons and the sticks (pad.c) */
void pad_memory_card_init(void);
void pad_vblank_update(void);	/* empty: called at the vertical blank and when the pads are set up */
void input_pump_frame(void);
int pad_just_pressed(int port, int mask);
int pad_type_get(int port);	/* PAD_NONE ... */
extern struct PadWord both_pads[2], last_joypad_buttons[2];
extern int stick_x_1, stick_y_1, stick_x_2, stick_y_2;	/* where the sticks stand: left x and y, right x and y */
/* Blocks of the heap are moved only while GameLoading is negative and input_frozen is 0. */
extern int GameLoading;
extern int input_frozen;
/* the text (text.c) */
extern MenuObject menu_font;
void menu_font_select(int slot, int proportional, int scale, int semi_transparent, short blend_mode, int depth);	/* -1 keeps a setting */
void menu_rgb_set(int red, int green, int blue);
void menu_text_init(int slots, int enabled);
void menu_picture_texture_init(MenuObject *picture, char *name, u_long *data);
short font_line_height(short slot);
/* printf's text at (x, y): %d, %c, %s and the font's own ~J codes */
void text_draw(int x, int y, unsigned char *format, ...);
void text_draw_centred(int x, int y, void *text, int sway);
void text_tick(void);	/* begins the text of a new frame */
/* the memory card's screen (menu.c; cardai.c) */
short memory_card_shell(u_char mode, u_char unread_option, u_long *card_tim);
void save_request_init(short slot, unsigned char *buffer, int size);	/* the save slot, and the saved game's buffer and size */
extern struct SaveName save_slot_names[];
/* the program itself (main.c; frontend.c), and the scripts */
extern u_long draw_frame;	/* which of the two pictures is current */
extern u_char one_sector_data[];	/* room for one sector; cd.c tests its address at run time */
extern XaTable *TablesForXa[];	/* the loaded XA tables */
extern CardProbe cardProbes[2];	/* what the last probe found in each */
extern char error_text_for_texture[4];	/* where the message for a full video memory is written; it is longer */
extern int MousePosX[2], MousePosY[2];	/* where each pad's mouse is along x and y */
extern int MouseMoveInX[2], MouseMoveOnY[2];	/* how far each pad's mouse moved, along x and y */
extern int scriptArgumentTotal;	/* how many arguments the script's call has */
/* For the thing whose script is told, or EVENT_FOR_ALL; the front end has no scripts, and three functions that do nothing here. */
void gp_event_dispatch(ScriptOwner *owner, int event, int count, ...);
int dialogue_command(int line, int angle);
LevelFace *wall_face_get(PlayerEntity *entity);

#endif
