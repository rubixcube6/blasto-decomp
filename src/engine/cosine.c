/* cosine.c: the table of cosines the sprites use, and how an angle finds its place in it. */
#include <sys/types.h>	/* u_char & co., which libgte.h needs */
#include <libgte.h>	/* rcos */
#include "engine.h"	/* the types and declarations all the programs share */

signed char cosines_array[256];	/* the table */

/* Fills the table: the cosines of 256 angles round the circle, each a 32nd of what rcos gives. */
void cosine_table_build(void)
{
    int index;

    for (index = 0; index < 256; index++)
        cosines_array[index] = rcos((index << 4) & 4080) >> 5;
}

/* Where an angle (0 to 1023, only its lower 16 bits count) stands in a table of 256: a quarter of it, without its sign. */
int angle_table_lookup(int angle)
{
    int index = (short)angle;

    if (index > 0)
        index = (unsigned)(angle << 16) >> 18;
    else
        index = -index >> 2;
    return index & 0xFF;
}
