/* heap.c: debug_hook, which the checks and error reports call, and the game's heap: a free list of blocks, with allocation, freeing,
   merging and size queries, the reports of fatal errors and debug messages, and moving a block in use. */
#include <sys/types.h>	/* u_int */
#include <stdio.h>	/* sprintf */
#include <memory.h>	/* memmove */
#include "engine.h"	/* the types and declarations all the programs share */

int heap_unused_word = 0;	/* cleared when the heap is set up; the game sets it around one of bof_load's allocations; nothing reads it */
/* nothing reads or writes these 20 bytes */
int heap_unused_word1 = 0, heap_unused_word2 = 0, heap_unused_word3 = 0, heap_unused_word4 = 0, heap_unused_word5 = 0;
LevelPassage level_link_map[50];	/* LEVELS.LK: which levels are next to each other; the front end reads no such file */
/* The end of the program's variables; no header declares it.  heap_free_list_init reports an error when it lies above HEAP_LIMIT. */
extern char _bss_objend[];
struct FreeBlock *freeHeapListFirst;	/* the first free block of the heap */
/* Live heap blocks: heap_allocate and memory_block_move add one, heap_free takes one away. */
int heap_block_count = 0;

/* An unfinished stub of the debug checks, just before debug_hook: empty, nothing calls it. */
void debug_unfinished(void)
{
}

/* Empty: called where a check fails (a heap block's tag, an allocation, a path in the LFS catalogue)
   and after an error report or debug message is formatted, where a debug build would report or stop. */
void debug_hook(void)
{
}

/* The last byte the program's bss may reach: the top 12 KB of the 2 MB of RAM are left to the stack. */
#define HEAP_LIMIT ((char *)0x801FCFFF)

/* Makes the heap area one free block of `size` bytes, and reports an error when the program's bss runs past
   HEAP_LIMIT. */
void heap_free_list_init(struct FreeBlock *heap, int size)
{
    freeHeapListFirst = heap;
    heap->next = 0;
    heap->previous = 0;
    heap->size = size;
    heap_unused_word = 0;
    if (HEAP_LIMIT < _bss_objend)
        error_report("Heap size is too large - change main.h!\n");
}

/* An unfinished stub of the heap's start-up, after heap_free_list_init: empty, nothing calls it. */
void heap_init_unfinished(void)
{
}

/* Merges free blocks that touch in memory, pass after pass until a whole pass finds none; 1 when any were merged. */
int heap_free_list_merge(void)
{
	struct FreeBlock *block, *other;
	int merged, any;

	any = 0;
	do {
		merged = 0;
		for (block = freeHeapListFirst; block != 0; block = block->next) {
			for (other = freeHeapListFirst; other != 0; other = other->next) {
				if (other == block)
					continue;
				if ((u_char *)other + other->size == (u_char *)block) {
					other->size += block->size;
					if (block->next)
						block->next->previous = block->previous;
					if (block->previous)
						block->previous->next = block->next;
					else
						freeHeapListFirst = block->next;
					merged = 1;
					break;
				}
				if ((u_char *)block + block->size == (u_char *)other) {
					block->size += other->size;
					if (other->next)
						other->next->previous = other->previous;
					if (other->previous)
						other->previous->next = other->next;
					else
						freeHeapListFirst = other->next;
					merged = 1;
					break;
				}
			}
			if (merged) {
				any = 1;
				break;
			}
		}
	} while (merged);
	return any;
}

/* Total bytes in the free list. */
int heap_free_total(void)
{
    struct FreeBlock *block;
    int total;

    total = 0;
    for (block = freeHeapListFirst; block != 0; block = block->next)
        total += block->size;
    return total;
}

/* Size of the largest block in the free list. */
int heap_free_largest(void)
{
    struct FreeBlock *block = freeHeapListFirst;
    u_long largest = 0;

    while (block != 0) {
        if (largest < block->size)
            largest = block->size;
        block = block->next;
    }
    return largest;
}

/* Size of the second largest block in the free list, 0 if it has fewer than two. */
u_long heap_free_second_largest(void)
{
    struct FreeBlock *block;
    u_long largest = 0;
    u_long second = 0;

    largest = second = 0;
    for (block = freeHeapListFirst; block != 0; block = block->next) {
        if (block->size >= largest) {
            second = largest;
            largest = block->size;
        } else if (block->size >= second) {
            second = block->size;
        }
    }
    return second;
}

/* Take a block out of the free list. */
static __inline__ void heap_unlink(struct FreeBlock *block)
{
    if (block->next != 0)
        block->next->previous = block->previous;
    if (block->previous != 0)
        block->previous->next = block->next;
    else
        freeHeapListFirst = block->next;
}

/* Return a block from heap_allocate to the free list, merging it with the free blocks that touch it. */
void heap_free(void *pointer)
{
    struct FreeBlock *freed;
    struct FreeBlock *block;
    struct FreeBlock *other;
    unsigned int size;

    freed = (struct FreeBlock *)((char *)pointer - 4);
    heap_block_count--;
    size = *(unsigned int *)freed;	/* the header word of a block in use: tag and size */
    *(unsigned int *)freed = 0;
    if ((size & HEAP_TAG_BITS) != HEAP_USED_TAG) {
        debug_hook();
        return;
    }
    size &= HEAP_SIZE_BITS;
    if (freeHeapListFirst == 0) {
        freed->size = size;
        freed->next = 0;
        freed->previous = 0;
        freeHeapListFirst = freed;
        return;
    }
    for (block = freeHeapListFirst; block != 0; block = block->next) {
        if (block->size + (unsigned int)block == (unsigned int)freed) {
            block->size += size;
            break;
        }
        if (block == (struct FreeBlock *)((char *)freed + size)) {
            freed->next = block->next;
            freed->previous = block->previous;
            freed->size = block->size + size;
            block = freed;
            if (block->next != 0)
                block->next->previous = block;
            if (block->previous != 0)
                block->previous->next = block;
            else
                freeHeapListFirst = block;
            break;
        }
    }
    if (block == 0) {
        /* no neighbour: it becomes the head of the list */
        freed->size = size;
        block = freed;
        block->next = freeHeapListFirst;
        if (block->next != 0)
            block->next->previous = block;
        block->previous = 0;
        freeHeapListFirst = block;
        block->size = size;
        return;
    }
    /* a second pass joins the neighbour on the other side */
    for (other = freeHeapListFirst; other != 0; other = other->next) {
        if (other == block)
            continue;
        if ((unsigned int)other + other->size == (unsigned int)block) {
            other->size += block->size;
            heap_unlink(block);
            break;
        }
        if ((unsigned int)block + block->size == (unsigned int)other) {
            block->size += other->size;
            heap_unlink(other);
            break;
        }
    }
    if (other == 0)
        return;
    for (other = freeHeapListFirst; other != 0; other = other->next) {
        if (other == block)
            continue;
        if ((unsigned int)other + other->size == (unsigned int)block) {
            other->size += block->size;
            heap_unlink(block);
            break;
        }
        if ((unsigned int)block + block->size == (unsigned int)other) {
            block->size += other->size;
            heap_unlink(other);
            break;
        }
    }
}

/* Takes a block of `size` bytes from the free list: from the highest free block that holds it, or from the largest
   one when `from_largest` is set.  When none fits it merges the free list and tries once more, then reports.
   Defined without a prototype: some callers pass a third argument. */
void *heap_allocate(size, from_largest)
    u_int size;
    int from_largest;
{
    char message[128];
    u_int requested;
    struct FreeBlock *block;
    struct FreeBlock *free_block;
    struct FreeBlock *fit;
    struct FreeBlock *largest;
    u_int largest_size;
    struct FreeBlock *highest_fit;

    requested = size;
    block = 0;
    size = (size + 7) & ~3;
    heap_block_count++;
    if (size < 12)
        size = 12;
    /* highest_fit and fit: the fitting block at the highest address; largest: the largest fitting block */
    highest_fit = 0;
    largest_size = 0;
    largest = 0;
    fit = 0;
    for (free_block = freeHeapListFirst; free_block != 0; free_block = free_block->next) {
        if (free_block->size >= size && highest_fit < free_block) {
            highest_fit = free_block;
            fit = free_block;
        }
        if (largest_size < free_block->size && free_block->size >= size) {
            largest_size = free_block->size;
            largest = free_block;
        }
    }
    if (from_largest) {
        if (largest != 0) {
            block = largest;
            if (block->size - size >= 12) {
                /* take the front; the rest stays on the list */
                free_block = (struct FreeBlock *)((char *)block + size);
                free_block->previous = block->previous;
                free_block->next = block->next;
                free_block->size = block->size - size;
                if (free_block->next != 0)
                    free_block->next->previous = free_block;
                if (free_block->previous != 0)
                    free_block->previous->next = free_block;
                else
                    freeHeapListFirst = free_block;
            } else {
                size = block->size;
                /* a slip: these two tests mean block; free_block is 0 after the scan, so they read near address 0 */
                if (free_block->next != 0)
                    block->next->previous = block->previous;
                if (free_block->previous != 0)
                    block->previous->next = block->next;
                else
                    freeHeapListFirst = block->next;
            }
        }
    } else if (fit != 0) {
        free_block = fit;
        if (free_block->size - size >= 12) {
            /* take the back, so the free block keeps its place on the list */
            free_block->size -= size;
            block = (struct FreeBlock *)((char *)free_block + free_block->size);
        } else {
            block = free_block;
            size = free_block->size;
            if (block->next != 0)
                block->next->previous = block->previous;
            if (block->previous != 0)
                block->previous->next = block->next;
            else
                freeHeapListFirst = block->next;
        }
    }
    if (block != 0) {
        *(u_int *)block = size | HEAP_USED_TAG;
        block = (struct FreeBlock *)((u_int *)block + 1);
    } else if (heap_free_list_merge() != 0) {
        sprintf(message, "NewMalloc almost ran out of space allocating %d, largest block %d", size,
                heap_free_largest());
        debug_message(message);
        return heap_allocate(requested, from_largest);
    } else {
        sprintf(message, "NewMalloc ran out of space trying %d, largest block %d, total free %d", size,
                heap_free_largest(), heap_free_total());
        error_report(message);
        sprintf(message, "MALLOC Block %d %d available wanted %d\n", heap_free_largest(), heap_free_total(), size);
        error_report(message);
    }
    return block;
}

/* Copies `length` bytes: by words, four at a time, when both pointers are word aligned, else byte by byte. */
void memory_copy(void *destination, void *source, int length)
{
    u_char *next_source = source;
    u_char *next_destination = destination;
    int copied;
    u_long word0, word1, word2, word3;
    if (((u_long)next_destination & 3) || ((u_long)next_source & 3)) {
        for (copied = 0; copied < length; copied++)
            *next_destination++ = *next_source++;
    } else {
        for (copied = 0; copied < length - 15;) {
            word0 = *(u_long *)next_source; next_source += 4;
            word1 = *(u_long *)next_source; next_source += 4;
            word2 = *(u_long *)next_source; next_source += 4;
            word3 = *(u_long *)next_source; next_source += 4;
            copied += 16;
            *(u_long *)next_destination = word0; next_destination += 4;
            *(u_long *)next_destination = word1; next_destination += 4;
            *(u_long *)next_destination = word2; next_destination += 4;
            *(u_long *)next_destination = word3; next_destination += 4;
        }
        for (; copied < length - 3; copied += 4) {
            *(u_long *)next_destination = *(u_long *)next_source;
            next_source += 4;
            next_destination += 4;
        }
        for (; copied < length; copied++)
            *next_destination++ = *next_source++;
    }
}

/* An unfinished stub of the allocators, just before heap_allocate_clear: empty, nothing calls it. */
void heap_allocate_unfinished(void)
{
}

/* A block of `size` bytes from the heap (from the largest free block when `from_largest` is set), zeroed when `clear`
   is set; 0 when there is none. */
void *heap_allocate_clear(int size, int from_largest, int clear)
{
    void *block;

    block = heap_allocate(size, from_largest, clear);
    if (block == 0) {
        debug_hook();
        return 0;
    }
    if (clear) {
        memory_fill(block, 0, size);
    }
    return block;
}

/* Frees a heap block unless the pointer is null. */
void heap_free_if_set(void *block)
{
    if (block)
        heap_free(block);
}

/* A zeroed heap block for `count` items of `size` bytes. */
void *heap_allocate_array(int count, int size)
{
    return heap_allocate_clear(count * size, 0, 1);
}

/* Resizes a heap block: the same block when the rounded size is unchanged, otherwise a new one holding as much of
   the old contents as fits, the old block freed. */
u_long *heap_reallocate(u_long *old, int length)
{
    u_long current;
    u_long size;
    u_long *block;

    current = 0;
    size = (length + 3) & ~3;
    if (old) {
        current = old[-1];
    }
    current &= HEAP_SIZE_BITS;
    current -= 4;
    if (current == size) {
        return old;
    }
    block = heap_allocate_clear(size, 0, 1);
    if (current < size) {
        memory_copy(block, old, current);
    } else {
        memory_copy(block, old, size);
    }
    heap_free_if_set(old);
    return block;
}

/* Formats a fatal error message with the frame number (the print is stubbed out), then crashes on purpose. */
void error_report(char *message)
{
    char buffer[256];
    GameState *game;

    game = MainGameData;
    game->error_flag = 1;
    if (game != 0) {
        sprintf(buffer, "Frame %d, FATAL ERROR :%s\n", game->frames, message);
    } else {
        sprintf(buffer, "FATAL ERROR :%s\n", message);
    }
    debug_hook();
    *CRASH_ADDRESS = 99;
}

/* Formats a debug message with the frame number (the print is stubbed out), unless the game is in quiet mode. */
void debug_message(char *message)
{
    char buffer[256];
    GameState *game;
    int saved;

    game = MainGameData;
    saved = game->error_flag;
    if (game != 0) {
        if (game->quiet_flag != 0) {
            return;
        }
        sprintf(buffer, "Frame %d MESSAGE %s\n", game->frames, message);
    } else {
        sprintf(buffer, "MESSAGE %s\n", message);
    }
    MainGameData->error_flag = 1;
    debug_hook();
    MainGameData->error_flag = saved;
}

/* Moves a block in use into the highest free block above it that holds it, or into the space it forms with a free
   block right after it, so that the heap packs towards its top; returns the new address, or 0 if it did not move. */
u_long *memory_block_move(u_long *block)
{
    u_long saved[3];
    struct FreeBlock *free_block;
    struct FreeBlock *best;
    u_long size;
    u_long needed;
    u_long remainder;
    int adjacent;
    int word_count;
    int last_index;
    int index;
    u_long last_word;
    u_long *words;
    u_long *moved;
    u_long *header;

    if (MainGameData->frames < 20)
        return 0;
    heap_block_count++;
    header = block - 1;
    size = *header;
    size &= HEAP_SIZE_BITS;
    size -= 4;
    needed = (size + 7) & ~3;
    if (needed < 12)
        needed = 12;
    best = 0;
    adjacent = 0;
    for (free_block = freeHeapListFirst; free_block != 0; free_block = free_block->next) {
        if (best < free_block && block < (u_long *)free_block) {
            if (free_block->size >= needed) {
                best = free_block;
                adjacent = 0;
            } else if (needed == (u_long)free_block - (u_long)block + 4) {
                best = free_block;
                adjacent = 1;
            }
        }
    }
    if (best == 0 || (u_long *)best < block)
        return 0;
    word_count = size >> 2;
    if (adjacent == 0) {
        remainder = best->size - needed;
        if (remainder >= 12) {
            best->size = remainder;
            moved = (u_long *)((u_char *)best + remainder);
        } else {
            moved = (u_long *)best;
            needed = best->size;
            if (best->next != 0)
                best->next->previous = best->previous;
            if (best->previous != 0)
                best->previous->next = best->next;
            else
                freeHeapListFirst = best->next;
        }
        *moved = needed | HEAP_USED_TAG;
        moved++;
        memory_copy(moved, block, size);
        heap_free_if_set(block);
        return moved;
    }
    /* The two blocks touch: free this one and allocate again from the joined space.  Freeing writes a list header
       over its first words and the new block's header lands inside the old data, so keep those words. */
    /* where the old block's last word is, counted from its first */
    last_index = (u_char *)block - (u_char *)best;
    words = block;
    last_index = ((last_index + size + best->size) >> 2) - 1;
    last_word = words[last_index];
    for (index = 0; index < 3 && index < word_count; index++)
        saved[index] = words[index];
    heap_free_if_set(block);
    moved = heap_allocate_clear(size, 0, 0);
    words = moved;
    memmove((u_char *)moved, (u_char *)block, size);
    if (last_index > 0 && last_index < word_count)
        moved[last_index] = last_word;
    for (index = 0; index < 3 && index < word_count; index++)
        words[index] = saved[index];
    return moved;
}

/* Moves the one block that the (up to four) pointed-to pointers all refer to,
   then points each of them at the new payload.  Returns 1 when it moved. */
int memory_block_relocate(u_long **first, u_long **second, u_long **third, u_long **fourth)
{
    u_long *block;
    u_long *moved;

    if (GameLoading >= 0 || input_frozen != 0) {
        return 0;
    }
    block = *first;
    if (second != 0) {
        if (block == 0) {
            block = *second;
        } else if (block != *second) {
            return 0;
        }
    }
    if (third != 0) {
        if (block == 0) {
            block = *third;
        } else if (block != *third) {
            return 0;
        }
    }
    if (fourth != 0) {
        if (block == 0) {
            block = *fourth;
        } else if (block != *fourth) {
            return 0;
        }
    }
    if (block == 0) {
        return 0;
    }
    if ((block[-1] & HEAP_TAG_BITS) != HEAP_USED_TAG) {
        return 0;
    }
    moved = memory_block_move(block);
    if (moved == 0) {
        return 0;
    }
    if (first != 0) {
        *first = moved;
    }
    if (second != 0) {
        *second = moved;
    }
    if (third != 0) {
        *third = moved;
    }
    if (fourth != 0) {
        *fourth = moved;
    }
    return 1;
}
