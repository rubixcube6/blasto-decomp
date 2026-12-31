/* Draws the coloured faces of a cell of the level that is far from the camera, or of an entity's model.  Far away nothing has to be cut up, which
   blf_emit_g3_near does with large faces, so this is the shorter one.  Called by DrawBLF for the cells more than 3400 in front, or for all while
   game->every_cell_drawn is set, with the camera's height in the level, and by entity_faces_draw (solid_model.c) with how much farther back the entity's faces are sorted.  The caller has given the GTE the
   matrix and put the fog's colour in the scratchpad.
   This is the developers' assembly, like sky_dome_emit, and written so from the start, as far as can be seen.  Not proven; what speaks for it:
     - the stack moves to the scratchpad before the function makes its frame and saves the registers, and a compiler's prologue always comes first;
     - it uses $28, which no compiled code here changes;
     - all 6 comparisons of two sizes go through $1, the assembler's own register, which the compiler never names.  In the whole game only five
       functions compare so: the two for faces far away (6 times each), the two for near ones (22 each) and sky_dome_emit (12).  The developers' C for
       the same work, blf_emit_g3, was compiled to 28 comparisons through $2 and $3;
     - it ends with two ends of a loop that nothing reaches.
   While the GTE turns one face, the corners of the next one are loaded, so the loop is always one face ahead.
   The instruction behind each branch stands in its slot and runs on both ways. */
void blf_emit_g3_far(LevelCell *cell, int unused_argument, int camera_y, int sort_offset)
{
	/* $1 to $6	one short value after another; at the start $4 is cell and $6 camera_y
	   $7		sort_offset
	   $8		faces_left
	   $9		face: the LevelFace, 44 bytes long here; in the loop the next one
	   $10		ordering_table
	   $11		address_mask: the part of a primitive's tag that is an address
	   $12		triangle: the next free primitive, a POLY_G3
	   $13		distance, then the list it leads to
	   $14		fog_start: fog_near_dist
	   $15		this face's z2 and farther_back
	   $16, $17, $18	the corners on the screen, y in the upper half; then their depths; then how far they fade, or the colours.  At first
			$16 and $17 are the heights that are compared and $18 the last face
	   $19		away
	   $20		fog_colour
	   $24, $28	the next face's x0 and y0, z0
	   $21, $22	its x1 and y1, z1
	   $23, $30	its x2 and y2, z2 and farther_back
	   $25		scratchpad: 44 fog_colour, 124 the time times 256, 136 under_water, 148 camera_y, 152 twice sort_offset, 160 reach */
	asm(".set noreorder\n"
	/* the whole stack moves to the end of the scratchpad, whose last word, 0x1F8003FC, keeps the old stack pointer */
	"	move	$2, $29\n"
	"	lui	$29, 0x1F80\n"
	"	ori	$29, $29, 0x03FC\n"
	"	sw	$2, 0($29)\n"
	"	addiu	$29, $29, -44\n"
	"	sw	$16, 0($29)\n"
	"	sw	$17, 4($29)\n"
	"	sw	$18, 8($29)\n"
	"	sw	$19, 12($29)\n"
	"	sw	$20, 16($29)\n"
	"	sw	$21, 20($29)\n"
	"	sw	$22, 24($29)\n"
	"	sw	$23, 28($29)\n"
	"	sw	$30, 32($29)\n"
	"	sw	$28, 36($29)\n"
	"	sw	$31, 40($29)\n"

	/* what the loop needs, in the scratchpad */
	"	lui	$25, 0x1F80\n"
	"	lw	$2, MainGameData\n"
	"	nop\n"
	"	lh	$3, 334($2)\n"			/* game->camera_under_water: the camera is under water */
	"	nop\n"
	"	sw	$3, 136($25)\n"
	"	lw	$2, MainGameData\n"
	"	nop\n"
	"	lw	$3, 368($2)\n"			/* game->ticks */
	"	nop\n"
	"	sll	$3, $3, 8\n"
	"	sw	$3, 124($25)\n"
	"	sw	$6, 148($25)\n"
	"	sll	$7, $7, 1\n"
	"	sw	$7, 152($25)\n"			/* twice sort_offset */
	"	lh	$8, 8($4)\n"			/* cell->faces.coloured_count */
	"	nop\n"
	"	beqz	$8, g3_far_done\n"
	"	nop\n"
	"	lw	$2, FrameFacesDrawnTotal\n"		/* all faces count as drawn, also those left out below */
	"	nop\n"
	"	addu	$2, $2, $8\n"
	"	sw	$2, FrameFacesDrawnTotal\n"
	"	lw	$9, 0($4)\n"			/* the faces stand behind the BlfCell, 96 bytes, that cell->data points to */
	"	nop\n"
	"	addiu	$9, $9, 96\n"

	/* reach: how far above and below the camera the faces are drawn, 9500 or what the level the player is in says (game->level->faces_reach) */
	"	addiu	$17, $0, 9500\n"
	"	lw	$16, MainGameData\n"
	"	nop\n"
	"	lw	$16, 1160($16)\n"
	"	nop\n"
	"	beqz	$16, g3_far_reach_known\n"
	"	nop\n"
	"	lw	$16, 144($16)\n"
	"	nop\n"
	"	beqz	$16, g3_far_reach_known\n"
	"	nop\n"
	"	move	$17, $16\n"
	"g3_far_reach_known:\n"
	"	sw	$17, 160($25)\n"
	"	lw	$16, 148($25)\n"
	"	nop\n"
	"	subu	$16, $16, $17\n"
	"	lh	$17, 10($9)\n"

	/* The faces are sorted by the height of their first corner, the highest first; y grows downwards.  Those more than reach above the camera are left
	   out: they stand at the start. */
	"g3_far_next_above:\n"
	"	addiu	$8, $8, -1\n"
	"	.set	noat\n"
	"	slt	$1, $16, $17\n"
	"	bnez	$1, g3_far_first_found\n"
	"	addiu	$9, $9, 44\n"			/* in the slot: also past the face that is found, so it goes one back */
	"	bnez	$8, g3_far_next_above\n"
	"	lh	$17, 10($9)\n"			/* face->y0 */
	"	j	g3_far_done\n"
	"	nop\n"

	"g3_far_first_found:\n"
	/* and those more than reach below it, at the end; $18 is the last face */
	"	addiu	$8, $8, 1\n"
	"	addiu	$9, $9, -44\n"
	"	lw	$17, 160($25)\n"
	"	lw	$16, 148($25)\n"
	"	nop\n"
	"	addu	$16, $16, $17\n"
	"	addiu	$18, $0, 44\n"
	"	multu	$8, $18\n"
	"	nop\n"
	"	nop\n"
	"	mflo	$18\n"
	"	addiu	$18, $18, -44\n"
	"	addu	$18, $18, $9\n"
	"	lh	$17, 10($18)\n"
	"g3_far_next_below:\n"
	"	addiu	$8, $8, -1\n"
	"	slt	$1, $17, $16\n"
	"	bnez	$1, g3_far_last_found\n"
	"	addiu	$18, $18, -44\n"
	"	bnez	$8, g3_far_next_below\n"
	"	lh	$17, 10($18)\n"
	"	j	g3_far_done\n"
	"	nop\n"

	"g3_far_last_found:\n"
	"	addiu	$8, $8, 1\n"
	"	lw	$10, FrameOt\n"
	"	lui	$11, 0x00FF\n"
	"	ori	$11, $11, 0xFFFF\n"
	"	lw	$12, NextPrimitive\n"
	"	lw	$14, fog_near_dist\n"
	"	lui	$20, 0x1F80\n"			/* the fog's colour, where the caller has put it */
	"	lw	$20, 44($20)\n"

	/* the first face's corners, for the GTE; the label is only for the two ends of the loop that nothing reaches */
	"g3_far_reload_face:\n"
	"	lw	$15, 28($9)\n"
	"	lw	$2, 12($9)\n"
	"	lwc2	$0, 8($9)\n"
	"	lwc2	$2, 16($9)\n"
	"	lwc2	$3, 20($9)\n"
	"	lwc2	$4, 24($9)\n"
	"	mtc2	$15, $5\n"
	"	mtc2	$2, $1\n"
	"	nop\n"
	"	nop\n"

	"g3_far_next_face:\n"
	/* rtpt turns this face's corners while those of the next one are loaded */
	"	.word	0x4A280030\n"
	"	lw	$24, 52($9)\n"
	"	lw	$28, 56($9)\n"
	"	lw	$21, 60($9)\n"
	"	lw	$22, 64($9)\n"
	"	addiu	$8, $8, -1\n"
	"	addiu	$9, $9, 44\n"			/* from here on $9 is the next face, and this one's colours are at -12 */
	"	.word	0x4B400006\n"			/* nclip */
	"	lw	$23, 24($9)\n"
	"	lw	$30, 28($9)\n"
	"	mfc2	$3, $24\n"			/* above 0: seen from the front */
	"	mtc2	$24, $0\n"			/* the next face's first corner; its z in the slot, on both ways */
	"	blez	$3, g3_far_face_done\n"
	"	mtc2	$28, $1\n"

	"	mfc2	$16, $12\n"
	"	mfc2	$17, $13\n"
	"	mfc2	$18, $14\n"
	"	srl	$4, $15, 11\n"			/* (face->farther_back & 15) * 32: how much farther back it is sorted */
	"	andi	$4, $4, 0x1E0\n"
	"	.word	0x4B58002D\n"			/* avsz3 */

	/* Under water the picture wavers: each corner moves by up to 8 dots to the side, by the cosine of its height and of the time.  A wave is 64 lines high
	   and takes 64 ticks. */
	"	lw	$2, 136($25)\n"
	"	lw	$5, 124($25)\n"
	"	beqz	$2, g3_far_corners_known\n"
	"	sra	$2, $16, 14\n"			/* y * 4, in the slot: also over water */
	"	la	$6, rcossin_tbl\n"
	"	sll	$2, $2, 6\n"
	"	addu	$2, $2, $5\n"
	"	andi	$2, $2, 0x3FFC\n"
	"	addu	$2, $2, $6\n"
	"	lw	$2, 0($2)\n"			/* the cosine is the upper half of the word */
	"	nop\n"
	"	sra	$2, $2, 25\n"
	"	addu	$16, $16, $2\n"
	"	sra	$2, $17, 14\n"			/* the second corner */
	"	sll	$2, $2, 6\n"
	"	addu	$2, $2, $5\n"
	"	andi	$2, $2, 0x3FFC\n"
	"	addu	$2, $2, $6\n"
	"	lw	$2, 0($2)\n"
	"	nop\n"
	"	sra	$2, $2, 25\n"
	"	addu	$17, $17, $2\n"
	"	sra	$2, $18, 14\n"			/* the third */
	"	sll	$2, $2, 6\n"
	"	addu	$2, $2, $5\n"
	"	andi	$2, $2, 0x3FFC\n"
	"	addu	$2, $2, $6\n"
	"	lw	$2, 0($2)\n"
	"	nop\n"
	"	sra	$2, $2, 25\n"
	"	addu	$18, $18, $2\n"
	"g3_far_corners_known:\n"
	"	sw	$16, 8($12)\n"
	"	sw	$17, 16($12)\n"
	"	sw	$18, 24($12)\n"

	/* Distance: a quarter of the mean depth, and more for a face that is far above or below the middle of the picture: by how much a quarter of the sum of
	   the three y differs from 96.  Then away: how far the face is beyond the place where fading starts, 4 times distance less fog_start. */
	"	mfc2	$13, $7\n"
	"	addu	$2, $16, $17\n"
	"	addu	$2, $2, $18\n"
	"	sra	$2, $2, 18\n"
	"	addiu	$2, $2, -96\n"
	"	bgez	$2, g3_far_height_known\n"
	"	addiu	$3, $0, -2000\n"		/* nothing reads it */
	"	negu	$2, $2\n"
	"g3_far_height_known:\n"
	"	addu	$13, $13, $2\n"
	"	sll	$19, $13, 2\n"
	"	subu	$19, $19, $14\n"

	/* a face with all three corners nearer than 48 is left out */
	"	mfc2	$16, $17\n"
	"	mfc2	$17, $18\n"
	"	mfc2	$18, $19\n"
	"	addiu	$2, $16, -48\n"
	"	addiu	$3, $17, -48\n"
	"	and	$2, $2, $3\n"
	"	addiu	$3, $18, -48\n"
	"	and	$2, $2, $3\n"
	"	bltz	$2, g3_far_face_done\n"
	"	nop\n"

	/* the colours of a face fade from 2000 in front of that place on; those of a nearer one stay as they are */
	"	slti	$1, $19, -2000\n"
	"	beqz	$1, g3_far_fade\n"
	"	addu	$2, $4, $13\n"			/* in the slot: on both ways */
	/* the colours, the first with the primitive's code */
	"	lw	$16, -12($9)\n"
	"	lw	$17, -8($9)\n"
	"	lw	$18, -4($9)\n"
	"	lw	$4, 152($25)\n"
	"	sll	$2, $2, 1\n"			/* the list: there are 2048, one for every two steps of distance */
	"	addiu	$2, $2, 150\n"
	"	addu	$2, $2, $4\n"
	"	andi	$13, $2, 0x1FFC\n"
	/* the triangle, 6 words long, goes in front of that list */
	"	addu	$2, $10, $13\n"
	"	lw	$3, 0($2)\n"
	"	lui	$5, 0x0600\n"
	"	and	$4, $3, $11\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($12)\n"
	"	and	$5, $12, $11\n"
	"	sw	$5, 0($2)\n"
	"	addiu	$12, $12, 28\n"			/* triangle += sizeof(POLY_G3) */
	"	sw	$16, -24($12)\n"
	"	sw	$17, -16($12)\n"
	"	sw	$18, -8($12)\n"
	"	mtc2	$21, $2\n"			/* the next face's other two corners */
	"	mtc2	$22, $3\n"
	"	mtc2	$23, $4\n"
	"	mtc2	$30, $5\n"
	"	move	$2, $28\n"
	"	bnez	$8, g3_far_next_face\n"
	"	move	$15, $30\n"
	"	j	g3_far_faces_done\n"
	"	nop\n"

	/* the same list for a face that fades */
	"g3_far_fade:\n"
	"	lw	$4, 152($25)\n"
	"	sll	$2, $2, 1\n"
	"	addiu	$2, $2, 150\n"
	"	addu	$2, $2, $4\n"
	"	andi	$13, $2, 0x1FFC\n"

	/* How far each corner fades: 4 times its depth beyond that place, from 0 to 4096.  The GTE mixes the colours one after another, and the next amount is
	   worked out meanwhile. */
	"	lw	$2, -12($9)\n"
	"	subu	$16, $16, $14\n"
	"	sll	$16, $16, 2\n"
	"	bgez	$16, g3_far_first_not_negative\n"
	"	mtc2	$2, $6\n"			/* the first colour, in the slot: on both ways */
	"	move	$16, $0\n"
	"g3_far_first_not_negative:\n"
	"	slti	$1, $16, 4096\n"
	"	bnez	$1, g3_far_first_fade_known\n"
	"	sll	$2, $2, 6\n"			/* its code's bit for half transparent becomes the sign, in the slot */
	"	addiu	$16, $0, 4096\n"

	"g3_far_first_fade_known:\n"
	/* to the fog's colour, whose parts the GTE wants 16 times as large; a half transparent face fades to black */
	"	bltz	$2, g3_far_fade_to_black\n"
	"	sll	$2, $20, 4\n"			/* in the slot: also for black */
	"	andi	$2, $2, 0xFF0\n"
	"	ctc2	$2, $21\n"
	"	srl	$2, $20, 4\n"
	"	andi	$2, $2, 0xFF0\n"
	"	ctc2	$2, $22\n"
	"	srl	$2, $20, 12\n"
	"	andi	$2, $2, 0xFF0\n"
	"	j	g3_far_fade_colour_known\n"
	"	ctc2	$2, $23\n"
	"g3_far_fade_to_black:\n"
	"	ctc2	$0, $21\n"
	"	ctc2	$0, $22\n"
	"	ctc2	$0, $23\n"
	"g3_far_fade_colour_known:\n"
	"	mtc2	$16, $8\n"
	"	subu	$17, $17, $14\n"
	"	sll	$17, $17, 2\n"
	"	.word	0x4A780010\n"			/* dpcs: the first corner */
	"	bgez	$17, g3_far_second_not_negative\n"
	"	lw	$2, -8($9)\n"			/* the second colour, in the slot */
	"	move	$17, $0\n"
	"g3_far_second_not_negative:\n"
	"	slti	$1, $17, 4096\n"
	"	bnez	$1, g3_far_second_fade_known\n"
	"	nop\n"
	"	addiu	$17, $0, 4096\n"
	"g3_far_second_fade_known:\n"
	"	swc2	$22, 4($12)\n"			/* the first colour is mixed */
	"	mtc2	$2, $6\n"
	"	mtc2	$17, $8\n"
	"	subu	$18, $18, $14\n"
	"	sll	$18, $18, 2\n"
	"	.word	0x4A780010\n"			/* dpcs: the second corner */
	"	bgez	$18, g3_far_third_not_negative\n"
	"	lw	$2, -4($9)\n"			/* the third colour, in the slot */
	"	move	$18, $0\n"
	"g3_far_third_not_negative:\n"
	"	slti	$1, $18, 4096\n"
	"	bnez	$1, g3_far_third_fade_known\n"
	"	nop\n"
	"	addiu	$18, $0, 4096\n"
	"g3_far_third_fade_known:\n"
	"	swc2	$22, 12($12)\n"
	"	mtc2	$2, $6\n"
	"	mtc2	$18, $8\n"
	"	addu	$2, $10, $13\n"
	"	and	$6, $12, $11\n"
	"	.word	0x4A780010\n"			/* dpcs: the third corner; the triangle goes into its list meanwhile */
	"	lw	$3, 0($2)\n"
	"	lui	$5, 0x0600\n"
	"	and	$4, $3, $11\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($12)\n"
	"	sw	$6, 0($2)\n"
	"	addiu	$12, $12, 28\n"
	"	swc2	$22, -8($12)\n"
	"	mtc2	$21, $2\n"
	"	mtc2	$22, $3\n"
	"	mtc2	$23, $4\n"
	"	mtc2	$30, $5\n"
	"	move	$2, $28\n"
	"	bnez	$8, g3_far_next_face\n"
	"	move	$15, $30\n"
	"	j	g3_far_faces_done\n"
	"	nop\n"

	/* also for a face that is not drawn */
	"g3_far_face_done:\n"
	"	mtc2	$21, $2\n"
	"	mtc2	$22, $3\n"
	"	mtc2	$23, $4\n"
	"	mtc2	$30, $5\n"
	"	move	$2, $28\n"
	"	bnez	$8, g3_far_next_face\n"
	"	move	$15, $30\n"
	"	j	g3_far_faces_done\n"
	"	nop\n"

	/* nothing reaches these two ends of the loop */
	"	bnez	$8, g3_far_reload_face\n"
	"	addiu	$12, $12, 28\n"
	"	bnez	$8, g3_far_reload_face\n"
	"	nop\n"
	"g3_far_faces_done:\n"
	"	.set	at\n"
	"	sw	$12, NextPrimitive\n"
	"g3_far_done:\n"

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
	"	lw	$31, 40($29)\n"
	"	addiu	$29, $29, 44\n"
	"	lw	$29, 0($29)\n"
	"	.set	reorder");
}
