/* card_file.c: the memory card: the card events (the DONGLE sample's functions), probing a slot, listing the game's files,
   reading, writing and deleting a save file, and a picture and palette loaded from a TIM file. */
#include <sys/types.h>	/* u_char */
#include <kernel.h>	/* struct DIRENTRY, the card event descriptors */
#include <sys/file.h>	/* O_CREAT, O_RDONLY, O_WRONLY */
#include <libgte.h>	/* SVECTOR & co.; libgpu.h needs them */
#include <libgpu.h>	/* TIM_IMAGE */
#include <libapi.h>	/* _card_clear, _card_write */
#include <libetc.h>	/* VSync */
#include <string.h>	/* strcpy, strcat */
#include <strings.h>	/* strncat */
#include "engine.h"	/* the types and declarations all the programs share */
#include "gpvm.h"	/* gp_thread, the running script thread in $s7 */

struct DIRENTRY save_menu_game_files[16];	/* the files on the card */
/* the card events, the DONGLE sample's: software (ev0-ev3) and hardware (ev10-ev13) I/O done, error, timeout, new card */
static u_long ev0, ev1, ev2, ev3;
static u_long ev10, ev11, ev12, ev13;
short card_file_scan(struct DIRENTRY *files, int channel, int *free_blocks);
short card_read();
short card_load();
/* the two memory-card device names */
char *card_device_names[] = { "bu00:", "bu10:" };

/* open and enable the card events (software and hardware) and clear both ports' probe state; the card itself is
   started with the pads (pad.c) */
void InitializeCardAndEvents(void)
{
	u_char port;

	EnterCriticalSection();
	ev0 = OpenEvent(SwCARD, EvSpIOE, EvMdNOINTR, 0);
	ev1 = OpenEvent(SwCARD, EvSpERROR, EvMdNOINTR, 0);
	ev2 = OpenEvent(SwCARD, EvSpTIMOUT, EvMdNOINTR, 0);
	ev3 = OpenEvent(SwCARD, EvSpNEW, EvMdNOINTR, 0);
	ev10 = OpenEvent(HwCARD, EvSpIOE, EvMdNOINTR, 0);
	ev11 = OpenEvent(HwCARD, EvSpERROR, EvMdNOINTR, 0);
	ev12 = OpenEvent(HwCARD, EvSpTIMOUT, EvMdNOINTR, 0);
	ev13 = OpenEvent(HwCARD, EvSpNEW, EvMdNOINTR, 0);
	ExitCriticalSection();
	EnableEvent(ev0);
	EnableEvent(ev1);
	EnableEvent(ev2);
	EnableEvent(ev3);
	EnableEvent(ev10);
	EnableEvent(ev11);
	EnableEvent(ev12);
	EnableEvent(ev13);
	for (port = 0; port < 2; port++)
		cardProbes[port].state = 0;
}

/* stop the card and close the events (inside a critical section, unlike the sample) */
void DeInitializeCardAndEvents(void)
{
    StopCARD();
    EnterCriticalSection();
    DisableEvent(ev0);
    DisableEvent(ev1);
    DisableEvent(ev2);
    DisableEvent(ev3);
    DisableEvent(ev10);
    DisableEvent(ev11);
    DisableEvent(ev12);
    DisableEvent(ev13);
    ExitCriticalSection();
    CloseEvent(ev0);
    CloseEvent(ev1);
    CloseEvent(ev2);
    CloseEvent(ev3);
    CloseEvent(ev10);
    CloseEvent(ev11);
    CloseEvent(ev12);
    CloseEvent(ev13);
}

/* wait for a software card event: 0 done, 1 error, 2 timeout, 3 new card */
int GetCardEventSw(void)
{
    do {
        if (TestEvent(ev0) == 1)
            return 0;
        if (TestEvent(ev1) == 1)
            return 1;
        if (TestEvent(ev2) == 1)
            return 2;
    } while (TestEvent(ev3) != 1);
    return 3;
}

/* clear the software card events */
void ClearCardEventsSw(void)
{
    TestEvent(ev0);
    TestEvent(ev1);
    TestEvent(ev2);
    TestEvent(ev3);
}

/* the same wait on the hardware card events */
int GetCardEventHw(void)
{
    do {
        if (TestEvent(ev10) == 1)
            return 0;
        if (TestEvent(ev11) == 1)
            return 1;
        if (TestEvent(ev12) == 1)
            return 2;
    } while (TestEvent(ev13) != 1);
    return 3;
}

/* clear the hardware card events */
void ClearCardEventsHw(void)
{
    TestEvent(ev10);
    TestEvent(ev11);
    TestEvent(ev12);
    TestEvent(ev13);
}

/* Probes the card in `channel` and records what it found in cardProbes: whether it answers, whether it is
 * formatted, and how many blocks are free. */
CardProbe *card_channel_probe(int channel)
{
    CardProbe *probe;
    u_char retry;
    int slot;
    int free_blocks;
    short status;

    retry = 1;
    VSync(0);
    VSync(0);
    VSync(0);
    slot = channel != 0;
    probe = &cardProbes[slot];
    status = card_info(channel);
    if (status == 1 || status == -3) {
        probe->state = status;
        status = card_read(channel);
        switch (status) {
        case -2:
            probe->state = 0;
            probe->status = status;
            probe->free_blocks = -1;
            break;
        case -4:
            probe->status = status;
            probe->free_blocks = -1;
            break;
        case 1:
            probe->status = status;
            do {
                VSync(0);
                status = card_file_scan(save_menu_game_files, channel, &free_blocks);
                if (status >= 0) {
                    retry = 0;
                    probe->free_blocks = free_blocks;
                    probe->file_count = status;
                } else {
                    switch (status) {
                    case -2:
                        retry = 0;
                        probe->state = 0;
                        probe->status = status;
                        probe->free_blocks = -1;
                        break;
                    case -5:
                        retry = 0;
                        probe->status = status;
                        probe->free_blocks = -1;
                        break;
                    case -3:
                        card_load(channel);
                        break;
                    default:
                        retry = 0;
                        break;
                    }
                }
            } while (retry);
            break;
        }
    } else {
        probe->status = -2;
        probe->state = status;
        probe->free_blocks = -1;
    }
    return probe;
}

/* Checks the card in `channel` and reads its first sector, to tell a formatted card from an unformatted one. */
short card_read(int channel)
{
	u_char sector[128];

	ClearCardEventsSw();
	_card_info(channel);
	switch ((short)GetCardEventSw()) {
	case 0:
	case 3:
		ClearCardEventsHw();
		_card_clear(channel);
		if ((short)GetCardEventHw() != 0)
			return -5;
		break;
	case 1:
		return -5;
	case 2:
		return -2;
	default:
		return -1;
	}
	ClearCardEventsHw();
	_card_read(channel, 0, sector);
	switch ((short)GetCardEventHw()) {
	case 1:
		return -5;
	case 2:
		return -2;
	case 0:
	case 3:
		break;
	default:
		return -1;
	}
	if (sector[0] != 'M')
		return -4;
	if (sector[1] != 'C')
		return -4;
	return (short)card_load(channel);
}

/* Checks the card in `channel`, clearing a new card's state first, and loads its directory. */
short card_load(int channel)
{
	ClearCardEventsSw();
	_card_info(channel);
	switch ((short)GetCardEventSw()) {
	case 3:
		ClearCardEventsHw();
		_card_clear(channel);
		if ((short)GetCardEventHw() != 0)
			return -5;
		break;
	case 1:
		return -5;
	case 0:
		break;
	case 2:
		return -2;
	default:
		return -1;
	}
	ClearCardEventsSw();
	_card_load(channel);
	switch ((short)GetCardEventSw()) {
	case 1:
		return -5;
	case 0:
		return 1;
	case 2:
		return -2;
	case 3:
		return -3;
	default:
		return -1;
	}
}

/* Free blocks on the card in `channel`: 15 minus the blocks (8 KB each) used by every save matching the game's path
 * prefix; -5 on an error, -2 with no card, -3 for a new card.  Nothing calls it. */
int memory_card_free_blocks(int channel)
{
	struct DIRENTRY entry;
	char name[8];
	int used = 0, slot;

	slot = channel != 0;
	strcpy(name, card_device_names[slot]);
	strcat(name, "*");
	ClearCardEventsSw();
	_card_info(channel);
	switch ((short)GetCardEventSw()) {
	case 0:
		if (firstfile(name, &entry)) {
			do
				used += entry.size >> 13;
			while (nextfile(&entry));
		}
		return (short)(15 - used);
	case 1:
		return -5;
	case 2:
		return -2;
	case 3:
		return -3;
	default:
		return -5;
	}
}

/* Formats the card in `channel`; 1 when it worked, -4 when not. */
int memory_card_format(int channel)
{
    channel = (channel != 0);
    if (format(card_device_names[channel]))
        return 1;
    return -4;
}

/* What the card in `channel` answers: 1: it is there, -2: there is none, -3: it is a new one. */
short card_info(int channel)
{
    ClearCardEventsSw();
    _card_info(channel);
    switch ((short)GetCardEventSw()) {
    case 0:
        return 1;
    case 1:
    case 2:
        return -2;
    case 3:
        return -3;
    default:
        return -2;
    }
}

/* The same, for the card in the other port. */
int card_info_other_port(int channel)
{
    ClearCardEventsSw();
    _card_info(channel);
    switch ((short)GetCardEventSw()) {
    case 0:
        return 1;
    case 1:
    case 2:
        return -2;
    case 3:
        return -3;
    default:
        return -2;
    }
}

/* Clears the new-card flag of the card in `channel` and waits for it. */
void card_clear(int channel)
{
    ClearCardEventsHw();
    _card_clear(channel);
    GetCardEventHw();
}

/* Lists the game's files on the card in `channel` into `files` and counts the card's free blocks; returns the number of files. */
short card_file_scan(struct DIRENTRY *files, int channel, int *free_blocks)
{
	char path[8];
	u_char count = 0;
	int used = 0;
	int slot;

	slot = channel != 0;
	strcpy(path, card_device_names[slot]);
	strcat(path, "*");
	ClearCardEventsSw();
	_card_info(channel);
	switch ((short)GetCardEventSw()) {
	case 0:
		if (firstfile(path, files)) {
			do {
				used += files->size >> 13;
				files++;
				count++;
			} while (nextfile(files));
		}
		files->size = END_OF_FILES;
		*free_blocks = 15 - used;
		return count;
	case 2:
		return -2;
	case 3:
		return -3;
	case 1:
	default:
		return -5;
	}
}

/* Reads the first 512 bytes of the card file `name` on `channel` into `buffer`. */
int file_read_sector(char *name, int channel, u_char *buffer)
{
    return (short)file_read_raw(name, buffer, 512, channel);
}

/* Deletes the file `name` from the card on `channel`; 1 when it worked, -5 when not. */
short card_file_delete(char *name, int channel)
{
	char path[32];
	int slot;

	slot = channel != 0;
	strcpy(path, card_device_names[slot]);
	strncat(path, name, 20);
	if (erase(path))
		return 1;
	return -5;
}

/* Unformats the card on `channel` by writing 0xFF frames: mode 1 only sector 0, mode 2 the whole card. */
void memory_card_unformat(int channel, u_char mode)
{
    u_char frame[128];
    short index;

    switch (mode) {
    case 0:
        break;
    case 1:
    case 2:
        for (index = 0; index < 128; index++)
            frame[index] = 0xFF;
        ClearCardEventsHw();
        _card_clear(channel);
        if ((short)GetCardEventHw() == 0) {
            _card_write(channel, 0, frame);
            GetCardEventHw();
            if (mode == 2) {
                for (index = 1; index < 1024; index++) {
                    _card_write(channel, index, frame);
                    GetCardEventHw();
                }
            }
        }
        break;
    }
}

/* Reads `size` bytes of the card file `name` in `channel` into `buffer`, trying three times; a negative code on failure. */
int file_read_raw(char *name, void *buffer, int size, int channel)
{
	char path[32];
	u_long tries = 3;
	u_char attempt;
	short result;
	long descriptor;
	int slot;

	if (!buffer)
		return -9;
	slot = channel != 0;
	strcpy(path, card_device_names[slot]);
	strncat(path, name, 20);
	for (attempt = 0; attempt < tries; attempt++) {
		descriptor = open(path, O_RDONLY);
		if (descriptor < 0) {
			result = -6;
		} else {
			VSync(0);
			if (read(descriptor, buffer, size) != size) {
				close(descriptor);
				result = -9;
			} else {
				if (close(descriptor) != -1)
					return 1;
				result = -7;
			}
		}
	}
	return result;
}

/* Writes a save to the card file `name` in `channel`, creating it (or making it again larger) when needed; a negative code on failure. */
int file_write_raw(struct DIRENTRY *file, char *name, u_char *buffer, int size, int channel)
{
	char path[32];
	short result = 0;
	u_char *header = buffer;
	u_char tries;
	int slot = channel != 0;
	u_char create;
	long descriptor;

	strcpy(path, card_device_names[slot]);
	strncat(path, name, 20);
	create = !file;
	tries = 2;
	do {
		if ((!create && file->size < header[3] << 13) || result < 0) {
			if (cardProbes[slot].free_blocks < header[3] - (file->size >> 13))
				return -12;
			create = 1;
			if (card_file_delete(name, channel) < 0)
				return -8;
		}
		if (create) {
			if (cardProbes[slot].free_blocks < header[3])
				return -12;
			descriptor = open(path, (header[3] << 16) | O_CREAT);
			if (descriptor < 0) {
				result = -10;
				debug_hook();
				continue;
			}
			close(descriptor);
		}
		descriptor = open(path, O_WRONLY);
		if (descriptor >= 0) {
			VSync(0);
			if (write(descriptor, buffer, size) == size) {
				if (close(descriptor) == descriptor)
					return 1;
				result = -7;
			} else {
				result = -8;
				close(descriptor);
			}
		} else {
			result = -6;
		}
	} while (tries--);
	return result;
}

/* Puts the palette and the picture of the TIM file `path`, the icon of a saved game, into the save's title frame `record`. */
void tim_header_load(u_char *record, char *path)
{
    TIM_IMAGE image;

    tim_stream_set(file_load2(path));
    tim_stream_next(&image);
    memory_copy(record + 128, image.paddr, 128);
    memory_copy(record + 96, image.caddr, 32);
    file_load2(0);
}
