/* pad_remap.c: which button of the pad stands for which by the player's settings, and filling memory. */
#include <sys/types.h>	/* u_char, u_long */
#include <libetc.h>	/* PADLup & co. */
#include "engine.h"	/* the types and declarations all the programs share */

u_char joypad_button_map[792];	/* which button of a pad does what */
u_short buttons_of_each_direction[8];	/* the bits of the direction buttons for each of eight directions */
/* the pad bit of each button number */
unsigned char button_pad_bits[] = { PADR1, PADR2, PADL1, PADL2, PADRup, PADRright, PADRdown, PADRleft };

/* Builds the pad remap tables from the button layout saved in the hand-off block: the game's buttons for every raw
 * button byte, and the D-pad masks for each combination of three bits, in the order analog_flip selects. */
void pad_remap_build(void)
{
	unsigned short forward_masks[3] = { PADLup, PADLright, PADLdown };
	unsigned short reverse_masks[3] = { PADLdown, PADLright, PADLup };
	unsigned char layout[8];
	unsigned char bit;
	short index;
	unsigned char value;	/* the swap's spare byte, then the buttons of one raw byte */
	unsigned short mask;

	memory_copy(layout, mailbox->table, 8);
	value = layout[0];
	layout[0] = layout[3];
	layout[3] = value;
	for (index = 0; index < 256; index++) {
		value = 0;
		for (bit = 0; bit < 8; bit++) {
			if ((index >> bit) & 1)
				value |= button_pad_bits[layout[bit]];
		}
		joypad_button_map[index] = value;
	}
	for (index = 0; index < 7; index++) {
		mask = 0;
		for (bit = 0; bit < 3; bit++) {
			if ((index >> bit) & 1) {
				if (mailbox->analog_flip == 0)
					mask |= forward_masks[bit];
				else if (mailbox->analog_flip == 1)
					mask |= reverse_masks[bit];
			}
		}
		buttons_of_each_direction[index] = mask;
	}
}

/* memory_fill was tuned by hand.  It stands here twice, and TUNE (engine.h) picks one: 0, plain C; 1, what was shipped. */
#if !TUNE
/* Fills `size` bytes with the low byte of `value`: single bytes up to a word boundary, then whole words, then the bytes that are left.  Faster than
   Sony's memset, which writes one byte at a time.  A size of 0 is only safe when the destination stands on a word boundary; anywhere else this runs on
   through the memory, as the shipped function does.
   This C is our reconstruction.  It takes the way of the shipped function, which was tuned by hand and stands in tuned/memory_fill.h. */
void memory_fill(void *destination, int value, int size)
{
	u_char *to = (u_char *)destination;
	u_long word;			/* the value in all four bytes */
	int count;

	value &= 0xFF;
	word = value;
	word = word << 8 | value;
	word = word << 8 | value;
	word = word << 8 | value;

	count = (int)to & 3;
	if (count != 0) {
		count = -count + 4;
		size -= count;
		if (size < 0) {		/* fewer bytes than up to the boundary */
			count += size;
			size = 0;
		}
		do {
			*to = word;
			count--;
			to++;
		} while (count != 0);
	}
	count = (u_long)size >> 2;
	while (count != 0) {
		count--;
		*(u_long *)to = word;
		to += 4;
	}
	count = size & 3;
	while (count != 0) {
		count--;
		*to = word;
		to++;
	}
}
#else
#include "tuned/memory_fill.h"	/* as it was shipped */
#endif
