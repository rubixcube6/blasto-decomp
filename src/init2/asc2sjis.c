/* asc2sjis.c: the Shift-JIS form of an ASCII save title */
#include <sys/types.h>	/* u_char, u_short */
#include <ctype.h>		/* isprint */
#include <stdio.h>		/* printf */
#include <string.h>		/* strlen (via strings.h) */
#include "asc2sjis.h"		/* this file's declarations */


/* where each kind of character starts in Shift-JIS (digits, capitals,
   small letters), then the codes of the punctuation */
static u_short ascii_table[3][2] = {{0x824F, 0x0030}, {0x8260, 0x0041}, {0x8281, 0x0061}};
static u_short ascii_k_table[] = {0x8140, 0x8149, 0x8168, 0x8194, 0x8190, 0x8193, 0x8195, 0x8166, 0x8169, 0x816A, 0x8196, 0x817B, 0x8143, 0x817C, 0x8144, 0x815E, 0x8146, 0x8147, 0x8171, 0x8181, 0x8172, 0x8148, 0x8197, 0x816D, 0x818F, 0x816E, 0x814F, 0x8151, 0x8165, 0x816F, 0x8162, 0x8170, 0x8150, 0x0000};

/* the Shift-JIS code of a printable ASCII character; 0 for any other */
int ascii2sjis(u_char ascii)
{
    int letter_class = 0;
    u_char category = 0;
    u_short code;

    printf("ASCII Code of %c is %d or Hex %x\n", ascii, ascii, ascii);
    if (ascii >= ' ' && ascii <= '/')
        category = 1;
    else if (ascii >= '0' && ascii <= '9')
        ;
    else if (ascii >= ':' && ascii <= '@')
        category = 11;
    else if (ascii >= 'A' && ascii <= 'Z')
        letter_class = 1;
    else if (ascii >= '[' && ascii <= '`')
        category = 37;
    else if (ascii >= 'a' && ascii <= 'z')
        letter_class = 2;
    else if (ascii >= '{' && ascii <= '~')
        category = 63;
    else {
        printf("bad ASCII code 0x%x\n", ascii);
        return 0;
    }
    if (category != 0)
        code = ascii_k_table[ascii - ' ' - (category - 1)];
    else
        code = ascii_table[letter_class][0] + ascii - ascii_table[letter_class][1];
    return code;
}



/* a debugging leftover: zero the start of destination and print a count;
   nothing calls it */
void CopyAsciiStringToShiftJIS(char *string, char *destination)
{
    int length;
    int index;

    length = strlen(string);
    destination[0] = 0x82;
    for (index = 1; index <= length; index++)
        ;
    destination[index] = 0;
    destination[index + 1] = 0;
    destination[index + 2] = 0;
    printf("Loop %d\n", index);
}



/* source as Shift-JIS, two bytes a character, ended by two zeros */
void asc2kanji(u_char *source, u_char *destination)
{
    u_char *end;
    int code;

    end = source + strlen(source);
    while (source < end) {
        code = ascii2sjis(*source++);
        *destination++ = code >> 8;
        *destination++ = code;
    }
    destination[0] = 0;
    destination[1] = 0;
}



/* print the bytes in hex and say whether the first 64 look like text;
   nothing calls it */
int isasc(const char *text)
{
    const u_char *current;
    int length;
    int score = 0;
    char character;

    length = strlen(text);
    if (length > 64)
        length = 64;
    for (current = (const u_char *)text; current < (const u_char *)text + length; current++)
        printf("x%x ", *current);
    for (current = (const u_char *)text; current < (const u_char *)text + length; current++) {
        character = *current;
        if (!isprint(character))
            return 0;
        if ((character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9'))
            score++;
        if (*current == 0x82 || *current == 0x60)
            score--;
    }
    return score >= 4;
}
