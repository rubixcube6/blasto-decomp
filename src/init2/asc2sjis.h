/* asc2sjis.h: the Shift-JIS form of a save title (asc2sjis.c) */
#ifndef ASC2SJIS_H
#define ASC2SJIS_H

#include <sys/types.h>	/* u_char, u_short, u_long */

void asc2kanji(u_char *source, u_char *destination);

#endif /* ASC2SJIS_H */
