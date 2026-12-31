/* sjis.c: the Shift-JIS conversions of the DONGLE sample's ASC2SJIS.C (sjis2ascii, ascii2sjis, asc2kanji); memory-card
   titles are Shift-JIS. */
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libgte.h>	/* SVECTOR & co.; libgpu.h needs them */
#include <libgpu.h>	/* TIM_IMAGE (engine.h) */
#include <string.h>	/* strlen */
#include "engine.h"	/* the types and declarations all the programs share */

int sjis2ascii(u_short sjis_code);
int ascii2sjis(u_char ascii_code);

/* a Shift-JIS code and its two bytes */
typedef union {
	u_short code;
	struct { u_char low, high; } bytes;
} ShiftJisCode;

/* Shift-JIS tables of Sony's samples: where digits, capitals and small letters start (code, ASCII), the codes of
   the punctuation, and the punctuation itself */
static u_short ascii_table[3][2] = {{0x824F, '0'}, {0x8260, 'A'}, {0x8281, 'a'}};
static u_short ascii_k_table[33] = {
	0x8140, 0x8149, 0x8168, 0x8194, 0x8190, 0x8193, 0x8195, 0x8166, 0x8169, 0x816A, 0x8196,
	0x817B, 0x8143, 0x817C, 0x8144, 0x815E, 0x8146, 0x8147, 0x8171, 0x8181, 0x8172, 0x8148,
	0x8197, 0x816D, 0x818F, 0x816E, 0x814F, 0x8151, 0x8165, 0x816F, 0x8162, 0x8170, 0x8150,
};

static char ascchar[33] = " !\"#$%&\"()*+,-./:;<=>?@[\\]^_`{|}~";

/* Converts up to 32 Shift-JIS characters to ASCII; returns 1 (and terminates the text) when any was found. */
int sjis_string_convert(u_short *source, u_char *destination)
{
	u_char found = 0;
	short index;

	for (index = 0; index < 32; index++) {
		destination[index] = sjis2ascii(source[index]);
		if (!destination[index])
			break;
		if (!found && destination[index] != 255 && destination[index])
			found++;
	}
	if (found)
		destination[index] = 0;
	return found;
}

/* The ASCII character for a byte-swapped Shift-JIS code: 0 for a half code, 255 when there is none. */
int sjis2ascii(u_short sjis_code)
{
	u_char ascii_code = -1;
	int index;
	u_char swap;
	ShiftJisCode value;

	value.code = sjis_code;
	swap = value.bytes.high;
	value.bytes.high = value.bytes.low;
	value.bytes.low = swap;
	if (value.bytes.high == 0 || value.bytes.low == 0)
		return 0;
	sjis_code = value.code;
	if (sjis_code >= 0x8260 && sjis_code <= 0x8279)
		ascii_code = 'A' + (sjis_code - 0x8260);
	else if (sjis_code >= 0x8281 && sjis_code <= 0x829A)
		ascii_code = 'a' + (sjis_code - 0x8281);
	else if (sjis_code >= 0x824F && sjis_code <= 0x8258)
		ascii_code = '0' + (sjis_code - 0x824F);
	else
		for (index = 0; index < 33; index++)
			if (ascii_k_table[index] == sjis_code)
				ascii_code = ascchar[index];
	return ascii_code;
}

/* Converts an ASCII string to Shift-JIS, two bytes per character, ending with two zero bytes. */
void asc2kanji(u_char *ascii_text, u_char *kanji_text)
{
    u_char *source = ascii_text;
    u_char *destination = kanji_text;
    u_char *end;
    int code, more;
    end = source + strlen(source);
    if (source < end) {
        do {
            code = ascii2sjis(*source++);
            destination[0] = (u_char)((u_long)code >> 8);
            destination++;
            destination[0] = (u_char)code;
            more = (source < end);
            destination++;
        } while (more);
    }
    destination[0] = 0;
    destination[1] = 0;
}

/* The Shift-JIS code of an ASCII character, or 0 when it has none. */
int ascii2sjis(u_char ascii_code)
{
	int sjis_code = 0;
	u_char group = 0;
	u_char punctuation = 0;

	if (ascii_code >= ' ' && ascii_code <= '/')
		punctuation = 1;
	else if (ascii_code >= '0' && ascii_code <= '9')
		group = 0;
	else if (ascii_code >= ':' && ascii_code <= '@')
		punctuation = 11;
	else if (ascii_code >= 'A' && ascii_code <= 'Z')
		group = 1;
	else if (ascii_code >= '[' && ascii_code <= '`')
		punctuation = 37;
	else if (ascii_code >= 'a' && ascii_code <= 'z')
		group = 2;
	else if (ascii_code >= '{' && ascii_code <= '~')
		punctuation = 63;
	else
		return 0;
	if (punctuation)
		sjis_code = ascii_k_table[ascii_code - ' ' - (punctuation - 1)];
	else
		sjis_code = ascii_table[group][0] + ascii_code - ascii_table[group][1];
	return sjis_code;
}
