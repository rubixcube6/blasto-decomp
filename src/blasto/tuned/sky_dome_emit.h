/* What the heights of the sky's first two lines start from: sky_dome_emit takes nine bits of each for a height and makes the next number out of it.
   They stand among the code, in front of the function that reads them, where the C compiler never puts data. */
asm(".text\n"
"	.globl	sky_height_seeds\n"
"sky_height_seeds:\n"
"	.word	0x492759A0\n"
"	.word	0x2F3789EC\n");

/* Draws the sky: a net of 9 rows of 8 quadrangles, each 6000 wide and deep, at the height game->sky, with a texture that moves, and darker the farther
   away it is.  The heights of its points differ by up to 511, in the same way in every frame.  Called by sky_dome_draw (game_frame.c), which has
   given the GTE the camera's matrix, with the texture's palette and page (GetClut, GetTPage), how far the texture has moved, 0 to 31 dots, and the
   colour with the code of a POLY_GT4.
   This is the developers' assembly, written so from the start, as far as can be seen.  Not proven; what speaks for it, from top to bottom:
     - the stack moves to the scratchpad before the function makes its frame and saves the registers, and a compiler's prologue always comes first;
     - it saves registers it never changes, and $30 twice, and gives them back in the same way;
     - it uses $28, which no compiled code here changes, as one more register;
     - four times it has `add`, which the compiler never writes;
     - $1 belongs to the assembler, and the compiler never names it.  Here it stands in all 12 comparisons of a depth and in front of every height, just as
       the assembler itself writes it for a single line with a big number: blt $21, 1000, label or and $2, $30, 0x01FF0000.  In the whole game only four
       other functions compare through it, those that draw the level's faces (tuned/blf_emit_g3_far.h);
     - the points go from the registers straight to the GTE, and the depths and colours straight back; Sony's macros for C go through the memory;
     - its two numbers stand among the code.
   What a compiler writes too, step by step: putting a quadrangle in front of the list, a quarter of the depth or 4095, the next number of a line, and
   the ends of the two loops.  The C in sky.c gives the same steps there, with other registers.  Both a person and a compiler write them so.
   So nothing here is marked as edited by hand: no compiled text shows through from which the edits could be told.
   A turn of the inner loop has six corners: 0, 2 and 4 on this row's line, 1, 3 and 5 on the next one.  They make two quadrangles, and the last two of
   them make a third one with the first two of the next turn.
   The instruction behind each branch stands in its slot and runs on both ways. */
void sky_dome_emit(int clut, int page, int scroll, int colour)
{
	/* $1 to $5	one short value after another; at the start $4 is clut and $5 page
	   $6		scroll
	   $7		colour
	   $8		turns_left: 3 in a row
	   $9		rows_left
	   $10		ordering_table
	   $11		address_mask: the part of a primitive's tag that is an address
	   $12		quadrangle: the POLY_GT4 at work
	   $13		the sky's place in the ordering table, in bytes
	   $14, $15, $24, $25	the texture's four corners: u and v, with the palette above the first and the page above the second
	   $16		x in the lower half, the sky's height in the upper one
	   $17		z
	   $21, $22, $23	the depths of three corners
	   $28		next_line: the number the next line's heights are taken from
	   $30		this_line: the same for this line */
	asm(".set noreorder\n"
	/* the whole stack moves to the end of the scratchpad, whose last word, 0x1F8003FC, keeps the old stack pointer */
	"	move	$2, $29\n"
	"	lui	$29, 0x1F80\n"
	"	ori	$29, $29, 0x03FC\n"
	"	sw	$2, 0($29)\n"
	"	addiu	$29, $29, -48\n"
	"	sw	$16, 0($29)\n"			/* nothing changes $18, $19, $20 and $31 */
	"	sw	$17, 4($29)\n"
	"	sw	$18, 8($29)\n"
	"	sw	$19, 12($29)\n"
	"	sw	$20, 16($29)\n"
	"	sw	$21, 20($29)\n"
	"	sw	$22, 24($29)\n"
	"	sw	$23, 28($29)\n"
	"	sw	$30, 32($29)\n"
	"	sw	$28, 36($29)\n"
	"	sw	$30, 40($29)\n"			/* a second time */
	"	sw	$31, 44($29)\n"

	/* the GTE's far colour is black: what is far away gets dark */
	"	ctc2	$0, $21\n"
	"	ctc2	$0, $22\n"
	"	ctc2	$0, $23\n"

	/* the texture's corners: 32 dots wide and high, moved by scroll */
	"	sll	$14, $4, 16\n"
	"	sll	$15, $5, 16\n"
	"	ori	$15, $15, 0x2000\n"		/* v = 32 */
	"	addiu	$24, $0, 32\n"			/* u = 32 */
	"	addiu	$25, $0, 8224\n"		/* u = 32, v = 32 */
	"	add	$14, $14, $6\n"			/* `add` would stop at an overflow; everywhere else the function has `addu` */
	"	add	$15, $15, $6\n"
	"	add	$24, $24, $6\n"
	"	add	$25, $25, $6\n"

	/* the heights of the first two lines, the next free primitive and what stays the same */
	"	lw	$30, sky_height_seeds\n"
	"	lw	$28, sky_height_seeds+4\n"		/* the second number */
	"	lw	$12, NextPrimitive\n"
	"	lui	$11, 0x00FF\n"
	"	ori	$11, $11, 0xFFFF\n"
	"	addiu	$9, $0, 9\n"
	"	addiu	$17, $0, -30000\n"

	"sky_next_row:\n"
	/* keeps the next line's heights as they are now: for the next row they are those of this line */
	"	addiu	$29, $29, -4\n"
	"	sw	$28, 0($29)\n"
	"	addiu	$8, $0, 3\n"
	"	lw	$2, MainGameData\n"
	"	nop\n"
	"	lw	$3, 308($2)\n"			/* game->sky in the lower half, the upper one is shifted out */
	"	ori	$16, $0, 0xA240\n"		/* x = -24000 */
	"	sll	$3, $3, 16\n"
	"	or	$16, $16, $3\n"
	"	addiu	$12, $12, 52\n"			/* the first quadrangle of a row also writes to the one before it, which nothing draws */
	"	lw	$10, FrameOt\n"
	"	addiu	$13, $0, 7928\n"		/* FrameOt + 1982, where sky_dome_draw puts the texture's window */
	"	mtc2	$7, $6\n"

	"sky_next_three:\n"
	/* The GTE turns corners 0, 1 and 2.  Each height is the sky's and 0 to 511 more, nine bits of the line's number. */
	"	.set	noat\n"
	"	lui	$1, 0x01FF\n"
	"	and	$2, $30, $1\n"
	"	addu	$2, $2, $16\n"
	"	mtc2	$2, $0\n"			/* corner 0: x, this line */
	"	mtc2	$17, $1\n"
	"	addiu	$17, $17, 6000\n"
	"	lui	$1, 0x01FF\n"
	"	and	$2, $28, $1\n"
	"	addu	$2, $2, $16\n"
	"	mtc2	$2, $2\n"			/* corner 1: x, the next line */
	"	mtc2	$17, $3\n"
	"	addiu	$16, $16, 6000\n"
	"	addiu	$17, $17, -6000\n"
	"	lui	$1, 0x01FF\n"
	"	and	$2, $30, $1\n"
	"	addu	$2, $2, $16\n"
	"	mtc2	$2, $4\n"			/* corner 2: x + 6000, this line */
	"	mtc2	$17, $5\n"
	"	addiu	$17, $17, 6000\n"
	"	nop\n"
	"	.word	0x4A280030\n"			/* rtpt */
	"	sw	$14, 12($12)\n"			/* the first quadrangle's texture, while rtpt runs */
	"	sw	$15, 24($12)\n"
	"	sw	$24, 36($12)\n"
	"	sw	$25, 48($12)\n"
	"	mfc2	$21, $17\n"			/* the depths of the three corners */
	"	mfc2	$22, $18\n"
	"	mfc2	$23, $19\n"

	/* the first quadrangle, corners 0 to 3, is drawn when corner 0 is 1000 to 22384 away */
	"	nop\n"
	"	slti	$1, $21, 1000\n"
	"	bnez	$1, sky_first_linked\n"
	"	nop\n"
	"	slti	$1, $21, 22385\n"
	"	beqz	$1, sky_first_linked\n"
	"	nop\n"
	/* it goes in front of the list; it is 12 words long */
	"	addu	$2, $10, $13\n"
	"	lw	$3, 0($2)\n"
	"	lui	$5, 0x0C00\n"
	"	and	$4, $3, $11\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($12)\n"
	"	and	$5, $12, $11\n"
	"	sw	$5, 0($2)\n"
	"	swc2	$12, 8($12)\n"			/* its corners 0 to 2 on the screen */
	"	swc2	$13, 20($12)\n"
	"	swc2	$14, 32($12)\n"
	"sky_first_linked:\n"
	/* the same corners in its neighbours, drawn or not */
	"	swc2	$12, -20($12)\n"		/* the quadrangle before it: corners 2 and 3 */
	"	swc2	$13, -8($12)\n"
	"	swc2	$14, 60($12)\n"			/* the second quadrangle: corner 0 */

	/* How dark each corner is: a quarter of its depth, 4095 at most.  The GTE mixes the colour with black by that amount.
	   A colour is stored only after the next corner's amount is known. */
	"	slti	$1, $21, 16381\n"
	"	bnez	$1, sky_corner_0_fade_known\n"
	"	sra	$3, $21, 2\n"			/* in the slot: also when 4095 replaces it */
	"	addiu	$3, $0, 4095\n"
	"sky_corner_0_fade_known:\n"
	"	mtc2	$3, $8\n"
	"	nop\n"
	"	nop\n"
	"	.word	0x4A780010\n"			/* dpcs: corner 0 */
	"	mfc2	$2, $22\n"			/* colour 2 in the GTE is the last one mixed */
	"	slti	$1, $22, 16381\n"
	"	bnez	$1, sky_corner_1_fade_known\n"
	"	sra	$3, $22, 2\n"
	"	addiu	$3, $0, 4095\n"
	"sky_corner_1_fade_known:\n"
	"	mtc2	$3, $8\n"
	"	sw	$2, 4($12)\n"			/* its colour 0 */
	"	sw	$2, -24($12)\n"			/* colour 2 of the one before */
	"	.word	0x4A780010\n"			/* dpcs: corner 1 */
	"	mfc2	$2, $22\n"
	"	slti	$1, $23, 16381\n"
	"	bnez	$1, sky_corner_2_fade_known\n"
	"	sra	$3, $23, 2\n"
	"	addiu	$3, $0, 4095\n"
	"sky_corner_2_fade_known:\n"
	"	mtc2	$3, $8\n"
	"	sw	$2, 16($12)\n"			/* its colour 1 */
	"	sw	$2, -12($12)\n"			/* colour 3 of the one before */
	"	.word	0x4A780010\n"			/* dpcs: corner 2 */
	"	mfc2	$2, $22\n"
	"	nop\n"
	"	sw	$2, 28($12)\n"			/* its colour 2 */
	"	sw	$2, 56($12)\n"			/* colour 0 of the second */

	/* corners 3, 4 and 5 */
	"	lui	$1, 0x01FF\n"
	"	and	$2, $28, $1\n"
	"	addu	$2, $2, $16\n"
	"	mtc2	$2, $0\n"			/* corner 3: x + 6000, the next line */
	"	mtc2	$17, $1\n"
	"	addiu	$16, $16, 6000\n"
	"	addiu	$17, $17, -6000\n"
	"	lui	$1, 0x01FF\n"
	"	and	$2, $30, $1\n"
	"	addu	$2, $2, $16\n"
	"	mtc2	$2, $2\n"			/* corner 4: x + 12000, this line */
	"	mtc2	$17, $3\n"
	"	addiu	$17, $17, 6000\n"
	"	lui	$1, 0x01FF\n"
	"	and	$2, $28, $1\n"
	"	addu	$2, $2, $16\n"
	"	mtc2	$2, $4\n"			/* corner 5: x + 12000, the next line */
	"	mtc2	$17, $5\n"
	"	addiu	$17, $17, -6000\n"
	"	addiu	$16, $16, 6000\n"		/* x is 18000 more than at the start: the next turn's corner 0 */
	"	.word	0x4A280030\n"			/* rtpt */

	/* the second quadrangle, corners 2 to 5, is drawn when corner 2 is 1000 to 22384 away */
	"	addiu	$12, $12, 52\n"
	"	slti	$1, $23, 1000\n"
	"	bnez	$1, sky_second_linked\n"
	"	nop\n"
	"	slti	$1, $23, 22385\n"
	"	beqz	$1, sky_second_linked\n"
	"	nop\n"
	"	sw	$14, 12($12)\n"
	"	sw	$15, 24($12)\n"
	"	sw	$24, 36($12)\n"
	"	sw	$25, 48($12)\n"
	"	addu	$2, $10, $13\n"
	"	lw	$3, 0($2)\n"
	"	lui	$5, 0x0C00\n"
	"	and	$4, $3, $11\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($12)\n"
	"	and	$5, $12, $11\n"
	"	sw	$5, 0($2)\n"
	"	swc2	$12, 20($12)\n"			/* its corners 1 to 3 on the screen; it has corner 0 already */
	"	swc2	$13, 32($12)\n"
	"	swc2	$14, 44($12)\n"
	"sky_second_linked:\n"
	"	swc2	$12, -8($12)\n"			/* the first one: corner 3 */
	"	swc2	$13, 60($12)\n"			/* the third one: corners 0 and 1 */
	"	swc2	$14, 72($12)\n"

	/* the colours of corners 3, 4 and 5, with the same steps; between them this line and the next get new numbers for their heights */
	"	mfc2	$21, $17\n"
	"	mfc2	$22, $18\n"
	"	mfc2	$23, $19\n"
	"	slti	$1, $21, 16381\n"
	"	bnez	$1, sky_corner_3_fade_known\n"
	"	sra	$3, $21, 2\n"
	"	addiu	$3, $0, 4095\n"
	"sky_corner_3_fade_known:\n"
	"	mtc2	$3, $8\n"
	"	nop\n"
	"	nop\n"
	"	.word	0x4A780010\n"			/* dpcs: corner 3 */
	"	srl	$2, $30, 24\n"			/* this line: less itself turned round by 8 bits */
	"	sll	$3, $30, 8\n"
	"	or	$3, $3, $2\n"
	"	subu	$30, $30, $3\n"
	"	mfc2	$2, $22\n"
	"	slti	$1, $22, 16381\n"
	"	bnez	$1, sky_corner_4_fade_known\n"
	"	sra	$3, $22, 2\n"
	"	addiu	$3, $0, 4095\n"
	"sky_corner_4_fade_known:\n"
	"	mtc2	$3, $8\n"
	"	sw	$2, 16($12)\n"			/* colour 1 of the second */
	"	sw	$2, -12($12)\n"			/* colour 3 of the first */
	"	.word	0x4A780010\n"			/* dpcs: corner 4 */
	"	srl	$2, $28, 24\n"			/* the next line */
	"	sll	$3, $28, 8\n"
	"	or	$3, $3, $2\n"
	"	subu	$28, $28, $3\n"
	"	mfc2	$2, $22\n"
	"	slti	$1, $23, 16381\n"
	"	bnez	$1, sky_corner_5_fade_known\n"
	"	sra	$3, $23, 2\n"
	"	addiu	$3, $0, 4095\n"
	"sky_corner_5_fade_known:\n"
	"	mtc2	$3, $8\n"
	"	sw	$2, 28($12)\n"			/* colour 2 of the second */
	"	sw	$2, 56($12)\n"			/* colour 0 of the third */
	"	.word	0x4A780010\n"			/* dpcs: corner 5 */
	"	mfc2	$2, $22\n"
	"	nop\n"
	"	sw	$2, 40($12)\n"			/* colour 3 of the second */
	"	sw	$2, 68($12)\n"			/* colour 1 of the third */

	/* The third quadrangle, from corners 4 and 5 to the next turn's 0 and 1, is drawn when corner 5 is 1000 to 22384 away.  The last turn of a row has
	   none: nothing follows it. */
	"	addiu	$12, $12, 52\n"
	"	addiu	$8, $8, -1\n"
	"	beqz	$8, sky_third_linked\n"
	"	nop\n"
	"	slti	$1, $23, 1000\n"
	"	bnez	$1, sky_third_linked\n"
	"	nop\n"
	"	slti	$1, $23, 22385\n"
	"	beqz	$1, sky_third_linked\n"
	"	nop\n"
	"	addu	$2, $10, $13\n"
	"	lw	$3, 0($2)\n"
	"	lui	$5, 0x0C00\n"
	"	and	$4, $3, $11\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($12)\n"
	"	and	$5, $12, $11\n"
	"	sw	$5, 0($2)\n"
	"	sw	$14, 12($12)\n"
	"	sw	$15, 24($12)\n"
	"	sw	$24, 36($12)\n"
	"	sw	$25, 48($12)\n"
	"sky_third_linked:\n"

	"	bnez	$8, sky_next_three\n"
	"	addiu	$12, $12, 52\n"			/* in the slot: the next turn's first, or the end of the row */

	/* the next row's near line is this row's far one, with the number it began with */
	"	lw	$30, 0($29)\n"
	"	addiu	$29, $29, 4\n"
	"	addiu	$9, $9, -1\n"
	"	bnez	$9, sky_next_row\n"
	"	addiu	$17, $17, 6000\n"		/* z, in the slot: also after the last row */
	"	.set	at\n"
	"	sw	$12, NextPrimitive\n"

	/* back to the registers and the stack of the caller */
	"	lw	$16, 0($29)\n"
	"	lw	$17, 4($29)\n"
	"	lw	$18, 8($29)\n"
	"	lw	$19, 12($29)\n"
	"	lw	$20, 16($29)\n"
	"	lw	$21, 20($29)\n"
	"	lw	$22, 24($29)\n"
	"	lw	$23, 28($29)\n"
	"	lw	$30, 32($29)\n"
	"	lw	$28, 36($29)\n"
	"	lw	$30, 40($29)\n"
	"	lw	$31, 44($29)\n"
	"	addiu	$29, $29, 48\n"
	"	lw	$29, 0($29)\n"
	"	.set	reorder");
}
