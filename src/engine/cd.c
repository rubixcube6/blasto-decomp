/* cd.c: opening files in BLASTO.LFS or on the CD, the CD read queue served from
   libcd's callbacks, and the per-frame callbacks. */
#include <sys/types.h>	/* u_char, u_long */
#include <libcd.h>	/* CdlFILE, CdlLOC, CdInit, CdControl, CdRead and the drive callbacks */
#include <libapi.h>	/* EnterCriticalSection, ExitCriticalSection */
#include <stdio.h>	/* sprintf */
#include <string.h>	/* strcmp & co. */
#include <ctype.h>	/* toupper */
#include "engine.h"	/* the types and declarations all the programs share */
#include "gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* One frame callback: called once a frame (with its argument, its context and the slot) until its count runs out. */
typedef struct FrameCallback {
	void (*callback)(int argument, void *context, struct FrameCallback *slot);
	int argument;
	void *context;
	int countdown;      /* further frames to run; 0: the last run */
	int running;        /* set while the callback runs */
	int last_frame;     /* the game frame it last ran in */
} FrameCallback;

FrameCallback timed_callback_slots[32];	/* the calls that wait for the next frame */
int CDOpenFile(char *path);
void cd_seek_issue(OpenFile *file, int offset, int unused);
void cd_seek_done_callback(unsigned char interrupt, unsigned char *result);
void cd_queue_read_step(void);
HandlePool *open_files;

int open_file_count = 0;
int cd_unused_word1 = 0, cd_unused_word2 = 0;	/* nothing reads these 8 bytes */
int file_load_size = 0;
int cd_unused_read_count = 0;
int cd_unused_edge_read_count = 0;
HandlePool *cd_request_pool = 0;
HandlePool *read_copy_pool = 0;
int spawn_load_gate = 0;	/* loads of spawned objects in flight (the game's cd2.c); type 0 file loads wait while it is set */
int cd_unused_word4 = 0, cd_unused_word5 = 0, cd_unused_word6 = 0;	/* nothing reads these 12 bytes */
int object_load_frame = 0;	/* the game frame of the last object load (the game's cd2.c); nothing reads it */
int cd_unused_word8 = 0, cd_unused_word9 = 0;	/* nothing reads these 8 bytes */
int cd_failed = 0;
int cd_unused_error_code = 0;
int cd_unused_flag = -1;
CdRequest *cd_queue_head = 0;
int cd_next_sector = -1;
int buffered_sector = -1;
GameState *MainGameData;

/* The size of an open file. */
int file_handle_size(OpenFile *file) {
    return file->file.size;
}

/* A new open-file record copied from BLASTO.DAT's (a file inside the data file shares its disc position). */
OpenFile *file_handle_clone(void) {
    OpenFile *file = handle_pool_allocate(open_files);
    memory_copy(file, DatFile, sizeof(OpenFile));
    memory_copy(&file->file, &DatFile->file, sizeof(CdlFILE));
    return file;
}

/* Opens a file: a member of BLASTO.LFS by name, or (movies and the data files themselves) a file on the CD. The
   three mode arguments are not read. */
OpenFile *cd_file_open(char *path, int mode1, int mode2, int mode3)
{
	char name[64];
	OpenFile *handle;
	LfsEntry *entry;
	int file;
	u_long index;
	if (strncmp(path, "LEVEL1\\MOVIES", 12) && strcmp(path, "BLASTO.DAT")
	    && strcmp(path, "BLASTO.LFS")) {
		strcpy(name, path);
		entry = lfs_resolve_path(name);
		if (!entry)
			return 0;
		handle = file_handle_clone();
		strcpy(handle->path, name);
		handle->file.size = entry->size;
		handle->start = entry->start;
		handle->position = 0;
		return handle;
	}
	sprintf(name, "\\%s", path);
	for (index = 0; index < strlen(name); index++)
		name[index] = toupper(name[index]);
	strcat(name, ";1");
	file = CDOpenFile(name);
	handle = (OpenFile *)file;
	strcpy(handle->path, path);
	if (file == 0 || file == -1)
		return 0;
	handle->position = 0;
	handle->start = 0;
	open_file_count++;
	return handle;
}

void *file_load_span_block = 0;	/* file_load_span's block */

/* Loads `size` bytes of file `path` into a heap block kept until the next call (the previous one is freed). */
void *file_load_span(char *path, int size) {
    void *old, *memory;
    char buffer[64];
    OpenFile *file[2];

    old = file_load_span_block;
    if (old != 0)
        heap_free_if_set(old);
    file_load_span_block = 0;
    if (path == 0)
        return 0;
    sprintf(buffer, "%s", path);
    file[0] = cd_file_open(buffer, 0, 0, 1);
    if (file[0] == 0)
        return 0;
    memory = heap_allocate_clear(size, 1, 1);
    file_load_span_block = memory;
    Read(file[0], memory, size);
    file_close(file);
    return file_load_span_block;
}

/* Loads file `path` whole into `destination`. */
void *file_load_whole(char *path, void *destination) {
    char buffer[80];
    OpenFile *file[2];
    int size;

    if (path == 0) return 0;
    sprintf(buffer, "%s", path);
    file[0] = cd_file_open(buffer, 0, 0, 1);
    if (file[0] == 0) return 0;
    size = file_handle_size(file[0]);
    Read(file[0], destination, size);
    file_close(file);
    return destination;
}

unsigned long *file_load2_block = 0;	/* file_load2's block */

/* Loads file `path` whole into a heap block kept until the next call (the previous one is freed); 0 frees it only. */
void *file_load2(char *path) {
    int size;
    void *old, *memory;
    char buffer[80];
    OpenFile *file[2];

    old = file_load2_block;
    if (old != 0)
        heap_free_if_set(old);
    file_load2_block = 0;
    if (path == 0)
        return 0;
    sprintf(buffer, "%s", path);
    file[0] = cd_file_open(buffer, 0, 0, 1);
    if (file[0] == 0)
        return 0;
    size = file_handle_size(file[0]);
    memory = heap_allocate_clear(size, 1, 1);
    file_load2_block = memory;
    Read(file[0], memory, size);
    file_close(file);
    return file_load2_block;
}

/* Loads file `path` whole into a new heap block, reporting an empty file. */
unsigned long *file_load(char *path) {
    int size;
    void *memory;
    char buffer[64];
    char message[64];
    OpenFile *file[1];

    if (path == 0)
        return 0;
    sprintf(buffer, "%s", path);
    file[0] = cd_file_open(buffer, 0, 0, 1);
    if (file[0] == 0) {
        file_load_size = 0;
        return 0;
    }
    size = file_handle_size(file[0]);
    if (size == 0) {
        sprintf(message, "File %s of size 0 tried to load!\n", path);
        error_report(message);
    }
    file_load_size = size;
    memory = heap_allocate_array(size, 1);
    Read(file[0], memory, size);
    file_close(file);
    return memory;
}

/* front_end_file_load's done callback: sets the caller's state to 1 when the data arrived, -1 when not. */
void file_load_done_callback(int status, int *state) {
    int result = 1;

    if (status == 0)
        result = -1;
    *state = result;
}

/* Reads `size` bytes at `offset` of file `path` into `destination` in the background.  `*state` is 0 while the read runs, then 1,
 * or -1 when it failed. */
int front_end_file_load(path, destination, offset, size, state, tag)
char *path;
u_char *destination;
int offset, size;
int *state;
int tag;
{
	OpenFile *handle;
	char name[64];
	int load_tag = tag;

	*state = 0;
	if (path == 0
	    || (sprintf(name, "%s", path),
		(handle = cd_file_open(name, 0, 0, 1)) == 0)) {
		*state = -1;
		return -1;
	}
	file_read_span_in_background(handle, offset, size, file_load_done_callback, 0,
			     (int)state, destination, 0, load_tag, "cd.c", 430, 1, 0);
	cd_queue_pump(0);
}

/* A done callback: copies the data to the record's destination, then clears and frees the record. */
void record_copy_done_callback(int source, int *record) {
    int destination = record[1], size = record[2];
    if (source) memory_copy((void *)destination, (void *)source, size);
    record[0] = 0;
    heap_free_if_set(record);
}

/* Where Read's bounce-buffer read copies its data when it is done (a record of read_copy_pool). */
typedef struct {
	void *destination;
	int size;
} ReadCopy;

/* Read's completion callback: copies the data from the bounce buffer to the caller's buffer. */
void bounce_buffer_copy_callback(unsigned char *base, int argument) {
    ReadCopy *copy = (ReadCopy *)argument;

    memory_copy(copy->destination, base + cd_queue_head->start_offset, copy->size);
}

/* Reads a whole open file into `destination`: straight in when the heap is short, otherwise through a bounce buffer
   and a copy, waiting until the read is done. */
void Read(OpenFile *file, void *destination, int size)
{
	if (destination) {
		loader_run_until_idle("cd.c", 470, "Read");
		if (heap_free_largest() < size + 8192) {
			file_read_span_in_background(file, -1, size, 0, 0, 0, destination, 0, 0, "cd.c", 474, 0, 0);
			loader_run_until_idle("cd.c", 475, "Read");
		} else {
			void *buffer = heap_allocate_clear(size + 4096, 0, 1);
			ReadCopy *copy = handle_pool_allocate(read_copy_pool);

			copy->destination = destination;
			copy->size = size;
			file_read_span_in_background(file, -1, size, bounce_buffer_copy_callback, 0, (int)copy, buffer, 0, 0, "cd.c", 488, 0, 1);
			while (cd_queue_head)
				cd_queue_pump(0);
			heap_free_if_set(buffer);
			handle_pool_free(read_copy_pool, copy);
		}
	}
}

/* Closes an open file: gives its handle back to the pool and clears the caller's pointer. */
void file_close(OpenFile **handle) {
    if (handle == 0 || *handle == 0) return;
    open_file_count--;
    handle_pool_free(open_files, *handle);
    *handle = 0;
}

/* Resets the CD drive. */
void cd_drive_reset(void) { CdInit(); }

/* Opens the file `path` of the CD itself; returns its handle, or 0 when it is not there.  Looking for it moves the drive, so
 * cd_next_sector is forgotten. */
int CDOpenFile(char *path)
{
	OpenFile *handle = handle_pool_allocate(open_files);
	u_char result[8];	/* nothing uses it */

	handle->position = 0;
	if (!CdSearchFile(&handle->file, path)) {
		handle_pool_free(open_files, handle);
		cd_next_sector = -1;
		return 0;
	} else {
		loader_run_until_idle("cd.c", 549, "CDOpenFile");
		cd_next_sector = -1;
		return (int)handle;
	}
}

/* 1 when the read queue is empty. */
int cd_queue_empty() { return cd_queue_head == 0; }

/* The sector where the named file starts on the disc; 0 when it is not found. */
int cd_path_to_sector(char *path)
{
    CdlFILE file;
    char name[64];	/* nothing uses it */

    if (CdSearchFile(&file, path) == 0) {
        cd_next_sector = -1;
        return 0;
    }
    return CdPosToInt(&file.pos);
}

/* Runs the frame callbacks and the read queue until both are idle. */
void loader_run_until_idle(void)
{
    while (frame_callbacks_run() || cd_queue_head != 0)
        cd_queue_pump(0);
}

int cd_recover_frame = 0;
int cd_last_free_frame = 0;
u_long request_serial_number = 1;	/* the next request's serial number */
int cd_unused_word10 = 0, cd_unused_word11 = 0, cd_unused_word12 = 0;	/* nothing reads these 12 bytes */

/* Retires the request at the head of the CD queue, moves the highest-priority one of the rest to the head and gives
 * it a buffer if it has none.  A negative priority is a function that is asked for it. */
void cd_request_retire(void)
{
    CdRequest *finished;
    CdRequest *best;
    CdRequest *best_previous;
    CdRequest *request;
    CdRequest *previous;
    int best_score;
    int score;

    best = finished = cd_queue_head;
    previous = 0;
    best_previous = 0;
    if (best == 0)
        return;
    best = best->next;
    handle_pool_free(cd_request_pool, finished);
    cd_queue_head = best;
    if (best == 0)
        return;
    best_score = 0;
    for (request = best; request != 0; request = request->next) {
        score = 0;
        if (request->priority > 0) {
            if (request == cd_queue_head || (score = request->priority) >= best_score) {
                best_score = score;
                best = request;
                best_previous = previous;
            }
        }
        if (request->priority < 0) {
            if (request == cd_queue_head || (score = ((int (*)())request->priority)(0, request->argument)) >= best_score) {
                best_score = score;
                best = request;
                best_previous = previous;
            }
        }
        previous = request;
    }
    if (best != cd_queue_head) {
        if (best_previous != 0)
            best_previous->next = best->next;
        best->next = cd_queue_head;
        cd_queue_head = best;
    }
    if (cd_queue_head != 0 && cd_queue_head->destination == 0 && cd_queue_head->length != 0) {
        if (cd_queue_head->pad != 0)
            cd_queue_head->destination = (u_char *)heap_allocate_clear(cd_queue_head->length + 4096, 0, 1);
        else
            cd_queue_head->destination = (u_char *)heap_allocate_clear(cd_queue_head->length, 0, 1);
        cd_queue_head->base = cd_queue_head->destination;
    }
}

/* After a read error: restores the head request from the copy kept after it and resets the drive when the previous
   error was less than 90 frames ago; the cached sector is forgotten and the request waits to be issued again. */
void cd_request_recover(void)
{
	CdRequest *next = cd_queue_head->next;
	u_char *base = cd_queue_head->base;

	memory_copy(cd_queue_head, cd_queue_head + 1, sizeof(CdRequest));
	cd_queue_head->next = next;
	cd_queue_head->base = base;
	cd_queue_head->destination = base;
	if (MainGameData) {
		if (MainGameData->frames < cd_recover_frame + 90)
			CdInit();
		cd_recover_frame = MainGameData->frames;
	} else {
		CdInit();
	}
	cd_next_sector = -1;
	buffered_sector = -1;
	cd_failed = 0;
	cd_queue_head->busy = CD_WAITING;
}

/* Run the CD queue one step: finish what the head request has done, drop it, or start its next drive command. */
void cd_queue_pump(int unused_argument)
{
	CdRequest *request;
	char unused[64];	/* nothing uses it */
	u_char result[8];
	CdlLOC location;

	/* walks to the end of the queue and does nothing there */
	for (request = cd_queue_head; request != 0; request = request->next)
		;
	if (cd_failed != 0)
		cd_request_recover();
	if (cd_busy_get() != 0 && MainGameData->frames - cd_last_free_frame < 900) {
		cd_next_sector = -1;
		buffered_sector = -1;
		return;
	}
	if (xa_streaming_get() != 0 && cd_queue_head != 0) {
		if (cd_busy_get() != 0 && MainGameData->player_locked != 0)
			return;
		xa_stream_stop();
		cd_next_sector = -1;
		buffered_sector = -1;
		return;
	}
	cd_last_free_frame = MainGameData->frames;
	while (1) {
		if (cd_queue_head == 0)
			return;
		if (cd_queue_head->busy == CD_WAITING && cd_queue_head->state == CD_SEEK) {
			while (1) {
				if (cd_queue_head == 0)
					return;
				if (cd_queue_head->poll == 0)
					break;
				if (cd_queue_head->poll(cd_queue_head->destination, cd_queue_head->argument) == 0)
					break;
				cd_request_retire();
			}
		}
		if (cd_queue_head->busy == CD_RUNNING)
			return;
		if (cd_queue_head->busy != CD_DONE)
			break;
		if (cd_queue_head->auto_close != 0)
			file_close(&cd_queue_head->file);
		cd_request_retire();
	}
	if (cd_queue_head->busy == CD_WAITING && cd_queue_head->state == CD_SEEK && MainGameData->frames > 20
	    && frame_callback_count() == 0 && cd_queue_busy() == 0 && heap_free_largest() < 65000)
		return;
	cd_queue_head->busy = CD_RUNNING;
	switch (cd_queue_head->state) {
	default:
		cd_unused_flag = 1;
		cd_queue_head->busy = CD_DONE;
		cd_queue_pump(0);
		break;
	case CD_FIRST_SECTOR:
	case CD_WHOLE_SECTORS:
	case CD_LAST_SECTOR:
		if (CdSync(1, result) == CdlComplete)
			cd_queue_read_step();
		else
			cd_queue_head->busy = CD_WAITING;
		break;
	case CD_SEEK:
		cd_seek_issue(cd_queue_head->file, cd_queue_head->offset, 1);
		break;
	case CD_SEEK_AGAIN:
		if (CdSync(1, result) == CdlComplete) {
			CdSyncCallback(cd_seek_done_callback);
			CdIntToPos(cd_next_sector, &location);
			CdControl(CdlSeekL, (u_char *)&location, result);
		} else {
			cd_queue_head->busy = CD_WAITING;
		}
		break;
	}
}

/* Adds a read request at the end of the CD queue and runs the queue one step.  The first request in an empty queue
   gets a heap buffer when it has none (`length` bytes, 4 KB more with `pad`); a copy of the request is kept after it. */
CdRequest *cd_request_push(int state, OpenFile *file, int offset, int length, CdRequestDone callback, CdRequestPoll poll,
                             int argument, u_char *destination, u_char *base, CdRequestDone done_callback, int priority,
                             const char *source_file, int line, int auto_close, int pad)
{
	CdRequest *request, *tail;

	EnterCriticalSection();
	request = (CdRequest *)handle_pool_allocate(cd_request_pool);
	if (!cd_queue_head) {
		cd_queue_head = request;
		if (!destination) {
			if (pad)
				destination = (u_char *)heap_allocate_clear(length + 4096, 0, 1);
			else
				destination = (u_char *)heap_allocate_clear(length, 0, 1);
			base = destination;
		}
	} else {
		for (tail = cd_queue_head; tail->next; tail = tail->next)
			;
		tail->next = request;
	}
	request->next = 0;
	request->state = state;
	request->file = file;
	request->offset = offset;
	request->length = length;
	request->callback = callback;
	request->serial = request_serial_number;
	request->poll = poll;
	request->done_callback = done_callback;
	request->priority = priority;
	request->argument = argument;
	request->busy = CD_WAITING;
	request->destination = destination;
	request->base = base;
	request->unused_zero = 0;
	request->pad = pad;
	request->auto_close = auto_close;
	memory_copy(request + 1, request, sizeof(CdRequest));
	ExitCriticalSection();
	cd_queue_pump(0);
	return request;
}

/* Reads `size` bytes at `offset` of an open file (-1: from its position) in the background.  What the cached sector
 * already holds is copied at once; the rest is queued.  A null file crashes on purpose, a size of 0 hangs. */
int file_read_span_in_background(OpenFile *file, int offset, int size, CdRequestDone callback, CdRequestPoll poll, int argument,
                         u_char *destination, CdRequestDone done_callback, int priority, const char *source_file, int line, int auto_close,
                         int pad)
{
	u_char *base;
	int count;

	if (file == 0)
		*CRASH_ADDRESS = 0;
	if (offset == -1)
		offset = file->position;
	base = destination;
	if (size == 0)
		for (;;)
			;
	if (CdPosToInt(&file->file.pos) + (offset + file->start) / 2048 == buffered_sector) {
		int first_byte, sector, within, last, end;

		if (base == 0) {
			if (pad)
				destination = (u_char *)heap_allocate_clear(size + 4096, 0, 1);
			else
				destination = (u_char *)heap_allocate_clear(size, 0, 1);
			base = destination;
		}
		first_byte = offset + file->start;
		sector = first_byte / 2048;
		within = first_byte % 2048;
		last = (first_byte + size - 1) / 2048;
		if (sector != last)
			end = 2048;
		else
			end = within + size;
		count = end - within;
		memory_copy(destination, one_sector_data + within, count);
		if ((offset + file->start) / 2048 == (offset + file->start + size - 1) / 2048) {
			if (callback)
				callback(base, argument);
			file->position += size;
			if (auto_close)
				file_close(&file);
			return 0;
		}
		destination += count;
		offset += count;
		size -= count;
	}
	cd_request_push(CD_SEEK, file, offset, size, callback, poll, argument, destination, base, done_callback, priority, source_file,
	               line, auto_close, pad);
	cd_queue_pump(0);
	return 0;
}

/* The CD read queue: requests served sector by sector from libcd's callbacks. */

/* Where a queued read lies in its file's disc area. */
#define START_BYTE(request) ((request)->offset + (request)->file->start)
#define FIRST_SECTOR(request) (START_BYTE(request) / 2048)
#define END_SECTOR(request) ((START_BYTE(request) + (request)->length - 1) / 2048 + 1)
#define SECTOR_REMAINDER(byte) ((byte) - (byte) / 2048 * 2048)

/* CdReadCallback handler of a queued read: copies the part of an edge sector that was asked for, steps the request
   to its next stage and, after the last one, calls the request's callback. */
void cd_read_done_callback(u_char interrupt, u_char *result)
{
    int status;
    int first_sector;
    int end_sector;
    int sector_offset;
    int sector_count;
    int copy_size;
    u_char *source;
    u_char *destination;
    u_char unused[8];	/* nothing uses it */

    restore_global_pointer();
    first_sector = FIRST_SECTOR(cd_queue_head);
    end_sector = END_SECTOR(cd_queue_head);
    status = interrupt;
    if (status == CdlComplete) {
        CdReadCallback(0);
        if (cd_queue_head == 0)
            return;
        switch (cd_queue_head->state) {
        case CD_FIRST_SECTOR:		/* the first sector, read into the sector buffer */
            buffered_sector = cd_next_sector - 1;
            sector_offset = SECTOR_REMAINDER(START_BYTE(cd_queue_head));
            /* the number of sectors the request spans */
            sector_count = END_SECTOR(cd_queue_head);
            sector_count -= FIRST_SECTOR(cd_queue_head);
            if (sector_count > 1) {
                memory_copy(cd_queue_head->destination, one_sector_data + sector_offset, 2048 - sector_offset);
                cd_queue_head->busy = CD_WAITING;
                cd_queue_head->destination += 2048 - sector_offset;
                if (sector_count > 2)
                    cd_queue_head->state = CD_WHOLE_SECTORS;
                else
                    cd_queue_head->state = CD_LAST_SECTOR;
                return;
            }
            /* the request's bytes from its offset in the sector buffer */
            source = one_sector_data;
            source += sector_offset;
            destination = cd_queue_head->destination;
            copy_size = cd_queue_head->length;
            break;
        case CD_WHOLE_SECTORS:		/* the whole sectors, read straight to the destination */
            cd_queue_head->state = CD_LAST_SECTOR;
            cd_queue_head->destination += (end_sector - first_sector - 2) * 2048;
            cd_queue_head->busy = CD_WAITING;
            return;
        case CD_LAST_SECTOR:		/* the last sector, read into the sector buffer */
            buffered_sector = cd_next_sector - 1;
            sector_offset = SECTOR_REMAINDER(START_BYTE(cd_queue_head) + cd_queue_head->length);
            if (sector_offset == 0)
                sector_offset = 2048;
            source = one_sector_data;
            destination = cd_queue_head->destination;
            copy_size = sector_offset;
            break;
        default:
            return;
        }
        memory_copy(destination, source, copy_size);
        if (cd_queue_head->callback != 0)
            cd_queue_head->callback(cd_queue_head->base, cd_queue_head->argument);
        cd_queue_head->busy = status;
    } else {
        CD_FAILED(status, CdReadCallback);
    }
}

/* CD read callback for a request whose ends are not sector aligned: copies the partial first and last sectors and moves the request on. */
void cd_edge_read_callback(u_char interrupt, u_char *result)
{
    CdRequest *request;
    int position;
    u_long status;

    restore_global_pointer();
    status = interrupt;
    if (status == CdlComplete) {
        CdReadCallback(0);
        request = cd_queue_head;
        if (request != 0 && request->state == CD_FIRST_SECTOR) {
            request->busy = status;
            buffered_sector = -1;
            position = request->offset + request->file->start;
            request->start_offset = position % 2048;
            if (request->callback != 0) {
                request->callback(request->base, request->argument);
            }
        }
    } else {
        CD_FAILED(status, CdReadCallback);
    }
}

/* Start the drive on the next stage of the request at the head of the queue: its first sector into the sector
   buffer (or, for a padded buffer, all its sectors at once), the whole sectors in between, or its last sector. */
void cd_queue_read_step(void)
{
    u_char result[8];
    CdlLOC location;
    int first_sector;
    int end_sector;
    int sector_count;

    if (cd_queue_head->file == 0)
        return;
    if (cd_queue_head->offset == -1)
        cd_queue_head->offset = cd_queue_head->file->position;
    if (cd_queue_head->length == 0)
        cd_queue_head->length = cd_queue_head->file->file.size - cd_queue_head->offset;
    first_sector = FIRST_SECTOR(cd_queue_head);
    end_sector = END_SECTOR(cd_queue_head);
    switch (cd_queue_head->state) {
    case CD_FIRST_SECTOR:		/* the first sector, or all of them */
        CdReadCallback(0);
        CdIntToPos(cd_next_sector, &location);
        CdControl(CdlSetloc, (u_char *)&location, result);
        if (cd_queue_head->pad != 0) {
            cd_unused_edge_read_count++;
            CdReadCallback(cd_edge_read_callback);
            CdRead(end_sector - first_sector, (u_long *)cd_queue_head->destination, CdlModeSpeed);
            cd_next_sector = CdPosToInt(&cd_queue_head->file->file.pos) + first_sector + end_sector;
            buffered_sector = -1;
        } else {
            cd_unused_read_count++;
            CdReadCallback(cd_read_done_callback);
            CdRead(1, (u_long *)one_sector_data, CdlModeSpeed);
            cd_next_sector = CdPosToInt(&cd_queue_head->file->file.pos) + first_sector + 1;
            buffered_sector = -1;
        }
        break;
    case CD_WHOLE_SECTORS:		/* the whole sectors; with none, finish the stage at once */
        sector_count = end_sector - first_sector;
        if (sector_count > 2) {
            CdReadCallback(0);
            CdIntToPos(cd_next_sector, &location);
            CdControl(CdlSetloc, (u_char *)&location, result);
            CdReadCallback(cd_read_done_callback);
            CdRead(sector_count - 2, (u_long *)cd_queue_head->destination, CdlModeSpeed);
        } else {
            cd_read_done_callback(CdlComplete, 0);
        }
        cd_next_sector = CdPosToInt(&cd_queue_head->file->file.pos) + end_sector - 1;
        break;
    case CD_LAST_SECTOR:		/* the last sector */
        CdReadCallback(0);
        CdIntToPos(cd_next_sector, &location);
        CdControl(CdlSetloc, (u_char *)&location, result);
        CdReadCallback(cd_read_done_callback);
        CdRead(1, (u_long *)one_sector_data, CdlModeSpeed);
        cd_next_sector = CdPosToInt(&cd_queue_head->file->file.pos) + end_sector;
        buffered_sector = -1;
        break;
    }
    cd_queue_head->file->position = cd_queue_head->offset + cd_queue_head->length;
}

/* CD sync callback after a seek: starts the queued request's read, or retries the seek after an error. */
void cd_seek_done_callback(u_char interrupt, u_char *result)
{
    CdRequest *request;
    u_long status;

    restore_global_pointer();
    status = interrupt;
    if (status == CdlComplete) {
        CdSyncCallback(0);
        request = cd_queue_head;
        if (request) {
            request->busy = CD_WAITING;
            request->state = CD_FIRST_SECTOR;
        }
    } else {
        CD_FAILED(status, CdSyncCallback);
    }
}

/* Checks the result of a CD seek and moves the queued request on, or marks it for another try. */
void cd_seek_check(u_long status)
{
    u_char location[8], result[8];
    int code;
    CdRequest *request;

    code = status & 0xFF;
    if (code == CdlComplete) {
        if (CdSync(1, result) == code) {
            request = cd_queue_head;
            request->busy = CD_RUNNING;
            CdSyncCallback(cd_seek_done_callback);
            CdIntToPos(cd_next_sector, (CdlLOC *)location);
            CdControl(CdlSeekL, location, result);
        } else {
            request = cd_queue_head;
            request->state = CD_SEEK_AGAIN;
            request->busy = CD_WAITING;
        }
    } else {
        CD_FAILED(code, CdSyncCallback);
    }
}

/* Seeks the CD to the sector holding `offset` of the queued request's file, unless the drive is already there. */
void cd_seek_issue(OpenFile *file, int offset, int unused)
{
    u_char result[8];
    CdlLOC location;
    int sector;

    sector = (offset + ((OpenFile *)cd_queue_head->file)->start) / 2048;
    if (CdSync(1, result) == CdlComplete) {
        if (sector + CdPosToInt(&file->file.pos) != cd_next_sector) {
            cd_next_sector = sector + CdPosToInt(&file->file.pos);
            CdIntToPos(cd_next_sector, &location);
            CdSyncCallback((CdlCB)cd_seek_check);
            CdControl(CdlSetloc, (u_char *)&location, result);
        } else {
            CdSyncCallback(0);
            cd_seek_done_callback(CdlComplete, 0);
        }
    } else {
        cd_queue_head->busy = CD_WAITING;
    }
}

/* Queues a background read of file `path` that calls `callback` when done (at once, with 0, when it cannot be opened). */
void file_load_in_background(char *path, CdRequestDone callback, u_long argument, u_long size)
{
    OpenFile *handle;

    if (path) {
        handle = cd_file_open(path, 0, 0, 1);
        if (handle == 0) {
            callback(0, argument);
        } else {
            file_read_span_in_background(handle, 0, size, callback, 0, argument, 0, 0, 0, "cd.c", 1515, 1, 1);
        }
    }
}

/* Reads a whole file in the background into `destination`, or into a new buffer when that is 0 (4 KB larger when
 * `pad` is set); a file that cannot be opened calls `callback` at once with handle 0. */
void file_read_whole_in_background(char *path, void (*callback)(), int argument, int unused, char *source_file, int line,
                  int pad, u_char *destination, int user_word)
{
    OpenFile *handle;
    int size;
    u_char *buffer;

    if (path != 0) {
        handle = cd_file_open(path, 0, 0, 1);
        if (handle == 0) {
            callback(0, argument);
            return;
        }
        size = file_handle_size(handle);
        if (destination == 0) {
            /* the buffer comes from the largest free block while the sector buffer exists */
            if (pad != 0) {
                if (one_sector_data)
                    buffer = heap_allocate_clear(size + 4096, 1, 1);
                else
                    buffer = heap_allocate_clear(size + 4096, 0, 1);
            } else {
                if (one_sector_data)
                    buffer = heap_allocate_clear(size, 1, 1);
                else
                    buffer = heap_allocate_clear(size, 0, 1);
            }
        } else {
            buffer = destination;
        }
        file_read_span_in_background(handle, 0, size, callback, 0, argument, buffer, 0, user_word, source_file, line, 1, pad);
    }
}

/* Empty: called once a frame and inside the wait loops of the menus, the memory
   card screens and the movie player. */
void cd_queue_service(void) {
}

/* file_lookup builds "name.ext" here. */
static char lookup_name[64];

/* Takes the finished requests out of the read queue, calling each one's done callback, closing its file when asked
   and freeing it. */
void cd_queue_finished_take(void)
{
    CdRequest *request = cd_queue_head;
    CdRequest *previous = 0;
    CdRequestDone done;

    while (request) {
        if (request->busy == CD_WAITING) {
            if (previous)
                previous->next = request->next;
            else
                cd_queue_head = request->next;
            done = request->done_callback;
            if (done) {
                done(request->base, request->argument);
                if (request->auto_close)
                    file_close(&request->file);
                heap_free_if_set(request);
            }
        }
        previous = request;
        request = request->next;
    }
}

/* Script native: its result is 1. */
int gp_result_one(void)
{
    gp_thread->result = 1;
    return GP_NEXT;
}

/* The path of a level file: LEVEL1\\<extension>\\<name>.<extension>, in a buffer of its own. */
char *file_lookup(char *name, char *extension)
{
    char *path = lookup_name;

    sprintf(path, "LEVEL1\\%s\\%s.%s", extension, name, extension);
    return path;
}

/* Claim the first empty slot of the 32-entry callback table. */
void frame_callback_add(void *callback, int argument, void *context)
{
    int index;
    FrameCallback *slot;

    for (index = 0; index < 32; index++) {
        if (timed_callback_slots[index].callback == 0) {
            slot = &timed_callback_slots[index];
            slot->callback = callback;
            slot->argument = argument;
            slot->context = context;
            slot->running = 0;
            slot->countdown = 0;
            slot->last_frame = 0;
            return;
        }
    }
}

/* Empties a callback slot. */
void frame_callback_clear(FrameCallback *slot) { slot->callback = 0; }

/* Runs every live callback once (after recovering a failed read), skipping a slot already running or one that already
   ran this game frame; returns how many ran. */
int frame_callbacks_run(void)
{
    int live;
    int index;
    FrameCallback *slot;

    live = 0;
    if (cd_failed)
        cd_request_recover();
    for (index = 0; index < 32; index++) {
        if (timed_callback_slots[index].callback == 0 || timed_callback_slots[index].running)
            continue;
        if (MainGameData) {
            int frame = MainGameData->frames;
            if (frame && frame == timed_callback_slots[index].last_frame)
                continue;
            timed_callback_slots[index].last_frame = frame;
        }
        live++;
        if (timed_callback_slots[index].countdown)
            timed_callback_slots[index].countdown--;
        slot = &timed_callback_slots[index];
        timed_callback_slots[index].running = 1;
        timed_callback_slots[index].callback(timed_callback_slots[index].argument, timed_callback_slots[index].context, slot);
        timed_callback_slots[index].running = 0;
        if (timed_callback_slots[index].countdown == 0)
            frame_callback_clear(slot);
    }
    return live;
}

/* The number of live callback slots. */
int frame_callback_count(void)
{
    int count = 0;
    int index;

    for (index = 0; index < 32; index++)
        if (timed_callback_slots[index].callback)
            count++;
    return count;
}

/* A debug print whose body this build leaves out: it takes a format and its values and does nothing. */
void debug_print_stub(char *format, ...)
{
}

/* The size of file `path`, or 0 when it cannot be opened. */
int file_get_size(char *path)
{
    OpenFile *file;
    int size;

    if (path) {
        file = cd_file_open(path, 1, 0, 1);
        if (file) {
            size = file_handle_size(file);
            file_close(&file);
            return size;
        }
    }
    return 0;
}

/* 1 while a queued read still has a destination to fill. */
int cd_queue_busy(void) {
  CdRequest *request = cd_queue_head;
  while (request) {
    if (request->destination) return 1;
    request = request->next;
  }
  return 0;
}

/* Script native 698: never written; no script calls it. */
int gp_unfinished_native_698(void) { return GP_NEXT; }
