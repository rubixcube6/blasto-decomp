/* Draws the faces of a model with joints that mirror their surroundings, and their shadows.  Such a face is not lit.  It shows a picture of the
   surroundings (ENVIRO.TIM), and the way a corner's normal points says which place of the picture the corner shows.  The caller has given the GTE a
   matrix made of the model's rotation and the camera's, so the picture slides over the model when either of them turns.
   This is mesh_emit_g3's copy: the same call, the same steps and registers, which are explained there; only what is its own has a comment here.  A face
   seen from behind goes on with the same shadow as one seen from the front, so both the shadow and the loop's end stand here once.
   Assembly tuned by hand from compiled C, like mesh_emit_g3; here `addi`, which the compiler never writes, and a move to the GTE that a later load
   undoes speak for it.  Not proven.
   The instruction behind each branch stands in its slot and runs on both ways.
   BY HAND marks the 23 places that look edited by hand, with the likely reason and the numbers they have in mesh_emit_g3; 25 to 28 are new.  How sure:
   as there, they are what is left when C that follows this function step by step is compiled without optimisation, and the C was written with this
   code in view.  That the steps for the three normals stand between one another is not marked: C can have that order as well. */
void draw_env_mapped(PlayerEntity *entity, int count)
{
	/* as in mesh_emit_g3, but
	   $9		triangle: a POLY_GT3, or the POLY_F3 of the shadow
	   $16		arc_cosines
	   $19		the face's colour; then depths, for the shadow
	   $21		loaded, but not used here (BY HAND 6, left over: one list of registers for the three mesh functions, so $21 stays free) */
	asm(".set noreorder\n"
	/* BY HAND 1, no reason found: the frame. Eight registers are saved from $fp up in 80 bytes; the compiler saves the same eight from $sp up, in 40.
	   Perhaps they stand in the places of 18 locals that the C had on the stack: without optimisation the compiler gives a function with 18 ordinary
	   int variables just this frame, 80 bytes with $30 at 72.  Not proven */
	"	addiu	$29, $29, -80\n"
	"	sw	$30, 72($29)\n"
	"	move	$30, $29\n"
	"	sw	$16, 0($30)\n"
	"	sw	$17, 4($30)\n"
	"	sw	$18, 8($30)\n"
	"	sw	$19, 12($30)\n"
	"	sw	$20, 16($30)\n"
	"	sw	$21, 20($30)\n"
	"	sw	$22, 24($30)\n"
	"	sw	$23, 28($30)\n"

	"	lui	$12, 0x1F80\n"
	"	ori	$12, $12, 0x0040\n"

	/* BY HAND 3, speed: the two parameters stay in $4 and $5; without optimisation the compiler keeps them in memory */
	"	lw	$2, 640($4)\n"
	"	lui	$3, 0x02FF\n"
	"	ori	$3, $3, 0xFFFF\n"
	"	and	$2, $2, $3\n"
	"	lui	$3, 0x3400\n"
	"	or	$2, $2, $3\n"
	"	sw	$2, -24($12)\n"
	"	lw	$2, 644($4)\n"
	"	nop\n"
	"	sw	$2, -20($12)\n"
	"	lw	$8, next_triangle_record\n"
	"	lw	$17, water_surface_picture_y\n"
	"	lw	$20, eye_beneath_sea\n"
	/* BY HAND 7, left over: the movement of the texture; only mesh_emit_gt3 uses it */
	"	lw	$21, picture_scrolls\n"
	"	lw	$22, FrameOt\n"
	"	andi	$20, $20, 7\n"
	"	lui	$24, 0x00FF\n"
	"	ori	$24, $24, 0xFFFF\n"
	/* BY HAND 8, left over: the length part of a tag; nothing reads it */
	"	lui	$25, 0xFF00\n"

	/* BY HAND 3, the count is tested in $5 */
	"	bgez	$5, mirror_faces_counted\n"
	/* BY HAND 4, speed: the count goes into the slot */
	"	move	$11, $5\n"
	"	lw	$2, cur_model\n"
	"	nop\n"
	"	lw	$11, 88($2)\n"
	/* BY HAND 5, speed: the wait for this load stands in front of the label, so that the other way does not wait */
	"	nop\n"
	"mirror_faces_counted:\n"
	"	beqz	$11, mirror_done\n"
	"	nop\n"
	"	lw	$3, MainGameData\n"
	"	nop\n"
	"	lw	$4, 100($3)\n"
	"	nop\n"
	"	addu	$4, $4, $11\n"
	"	sw	$4, 100($3)\n"

	"	lw	$2, model_shadow_faces\n"
	"	nop\n"
	"	beqz	$2, mirror_shadow_known\n"
	"	nop\n"
	"	ori	$11, $11, 0x1000\n"
	"	lw	$5, model_shadow_y\n"
	"	lw	$4, shadow_place_x\n"
	"	lw	$3, 0($2)\n"
	"	sw	$5, -60($12)\n"
	"	sw	$4, -64($12)\n"
	"	sw	$3, -56($12)\n"
	"mirror_shadow_known:\n"
	"	lw	$6, NextPrimitive\n"

	"mirror_next_face:\n"
	"	lw	$3, 0($8)\n"
	"	lh	$4, 4($8)\n"
	"	srl	$2, $3, 16\n"
	"	andi	$3, $3, 0xFFFF\n"
	"	sll	$7, $3, 2\n"
	"	addu	$3, $7, $12\n"
	"	lw	$13, 0($3)\n"
	"	sll	$10, $2, 2\n"
	"	addu	$2, $10, $12\n"
	"	lw	$14, 0($2)\n"
	"	sll	$23, $4, 2\n"
	"	addu	$4, $23, $12\n"
	"	lw	$15, 0($4)\n"

	"	mtc2	$13, $12\n"
	"	mtc2	$14, $13\n"
	"	mtc2	$15, $14\n"
	/* BY HAND 9, left over: nothing reads the address of vertex_fog, but its two instructions fill the wait that nclip needs; Sony's gte_nclip has two nops there */
	"	lui	$3, 0x8003\n"
	"	ori	$3, $3, 0x4440\n"
	"	.word	0x4B400006\n"
	/* BY HAND 10, speed: the first normal's x and y are read while nclip runs, and go to the GTE after it */
	"	lw	$4, 8($8)\n"

	"	move	$18, $20\n"
	"	sra	$2, $13, 16\n"
	"	subu	$2, $2, $17\n"
	"	sra	$2, $2, 31\n"
	"	andi	$2, $2, 4\n"
	"	xor	$18, $18, $2\n"
	/* BY HAND 11, speed: the side comes straight from the GTE; Sony's gte_stopz goes through memory */
	"	mfc2	$2, $24\n"
	/* BY HAND 10, the first normal's x and y go to the GTE */
	"	mtc2	$4, $0\n"
	"	blez	$2, mirror_triangle_done\n"
	/* BY HAND 28, no reason found: a move of $5 to the normal's z in the slot, which the load below undoes; nothing has been put into $5 for it */
	"	mtc2	$5, $1\n"			/* in the slot; of no use: the load of the normal's z below replaces it */
	"	move	$9, $6\n"
	"	sra	$2, $14, 16\n"
	"	subu	$2, $2, $17\n"
	"	sra	$2, $2, 31\n"
	"	andi	$2, $2, 2\n"
	"	xor	$18, $18, $2\n"
	"	sra	$2, $15, 16\n"
	"	subu	$2, $2, $17\n"
	"	sra	$2, $2, 31\n"
	"	andi	$2, $2, 1\n"
	"	xor	$18, $18, $2\n"

	/* The GTE turns the three normals one after another, and the function goes on with something else meanwhile: the steps for the three corners stand
	   between one another. */
	/* BY HAND 13, speed: the normals are read from the face's own address; Sony's macros get an address of their own each */
	"	lwc2	$1, 12($8)\n"
	"	sw	$14, 20($9)\n"
	"	sw	$15, 32($9)\n"
	"	.word	0x4A480012\n"			/* rt: turns the first normal */
	"	lw	$5, -20($12)\n"
	"	addiu	$2, $18, -7\n"
	"	beqz	$2, mirror_distance_known\n"
	/* BY HAND 14, speed: -32 goes into the slot, and a jump over the other value goes away */
	"	addiu	$2, $0, -32\n"
	"	addiu	$2, $0, 896\n"
	"mirror_distance_known:\n"
	"	addu	$2, $2, $5\n"
	"	lui	$5, 0x8003\n"
	"	ori	$5, $5, 0x4080\n"
	"	addu	$4, $7, $5\n"
	"	lw	$3, 0($4)\n"
	"	lui	$5, 0x0900\n"			/* the triangle's length in words, while the depth is loaded */
	"	addu	$3, $3, $2\n"
	"	srl	$3, $3, 1\n"
	"	andi	$3, $3, 0x1FFC\n"
	"	addu	$3, $3, $22\n"
	"	lw	$2, 0($3)\n"
	"	nop\n"
	"	and	$4, $2, $24\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($9)\n"
	"	and	$5, $9, $24\n"
	"	sw	$5, 0($3)\n"

	/* BY HAND 25, speed: x and y of the turned normal come straight from the GTE; Sony's gte_stlvnl0 and gte_stlvnl1 go through memory */
	"	mfc2	$4, $25\n"			/* x and y of the turned first normal */
	"	mfc2	$5, $26\n"
	"	lw	$19, 32($8)\n"			/* face->colour, the same for all three corners */
	/* BY HAND 13, the same */
	"	lwc2	$0, 16($8)\n"
	"	lwc2	$1, 20($8)\n"
	"	sw	$19, 16($9)\n"
	"	sw	$19, 28($9)\n"
	"	.word	0x4A480012\n"			/* rt: the second normal */
	/* The first corner's place in the picture.  x and y of its normal, each from -32767 to 32767, become a place in arc_cosines, whose entries have
	   two bytes, and the angle found there becomes u or v, each 0 to 127. */
	"	la	$16, arc_cosines\n"
	"	sra	$4, $4, 5\n"
	/* BY HAND 26, no reason found: addi, six times. The compiler always writes addiu; the only difference is that addi stops the program at an overflow, and there can be none */
	"	addi	$4, $4, -1024\n"
	"	negu	$4, $4\n"
	"	andi	$4, $4, 0x7FE\n"
	"	addu	$4, $4, $16\n"
	"	lh	$2, 0($4)\n"
	"	sra	$5, $5, 5\n"
	/* BY HAND 26, the same */
	"	addi	$5, $5, -1024\n"
	"	negu	$5, $5\n"
	"	andi	$5, $5, 0x7FE\n"
	"	addu	$5, $5, $16\n"
	"	lh	$3, 0($5)\n"
	"	lui	$4, 0x0070\n"			/* getClut(768, 1): the picture's palette */
	"	sra	$2, $2, 5\n"
	"	andi	$2, $2, 0xFF\n"
	"	sll	$3, $3, 3\n"
	"	andi	$3, $3, 0xFF00\n"
	"	or	$2, $2, $3\n"
	"	or	$2, $2, $4\n"
	"	sw	$2, 12($9)\n"
	"	sw	$13, 8($9)\n"
	"	sw	$19, 4($9)\n"

	/* BY HAND 25, the same */
	"	mfc2	$4, $25\n"			/* the turned second normal */
	"	mfc2	$5, $26\n"
	/* BY HAND 13, the same */
	"	lwc2	$0, 24($8)\n"
	"	lwc2	$1, 28($8)\n"
	"	addiu	$6, $6, 40\n"
	/* BY HAND 27, needed: a command must not follow its load at once. Sony's gte_rt brings two nops for that; here one of their places has other work and one nop stands */
	"	nop\n"
	"	.word	0x4A480012\n"			/* rt: the third normal */
	/* the second corner's place in the picture */
	"	sra	$4, $4, 5\n"
	/* BY HAND 26, the same */
	"	addi	$4, $4, -1024\n"
	"	negu	$4, $4\n"
	"	andi	$4, $4, 0x7FE\n"
	"	addu	$4, $4, $16\n"
	"	lh	$2, 0($4)\n"
	"	sra	$5, $5, 5\n"
	/* BY HAND 26, the same */
	"	addi	$5, $5, -1024\n"
	"	negu	$5, $5\n"
	"	andi	$5, $5, 0x7FE\n"
	"	addu	$5, $5, $16\n"
	"	lh	$3, 0($5)\n"
	"	lui	$4, 0x00B8\n"			/* getTPage(1, 1, 512, 256): its page, 8 bits a dot; a transparent face is added to what is behind it */
	"	sra	$2, $2, 5\n"
	"	andi	$2, $2, 0xFF\n"
	"	sll	$3, $3, 3\n"
	"	andi	$3, $3, 0xFF00\n"
	"	or	$2, $2, $3\n"
	"	or	$2, $2, $4\n"
	"	sw	$2, 24($9)\n"

	"	andi	$2, $18, 7\n"
	"	xori	$2, $2, 7\n"
	"	beqz	$2, mirror_colours_done\n"
	/* BY HAND 17, speed: the plain colour is loaded in the slot; the nop that waited for it has stayed */
	"	lw	$3, -24($12)\n"
	"	nop\n"
	"	andi	$2, $18, 1\n"
	"	bnez	$2, mirror_third_colour_done\n"
	/* BY HAND 18, speed: the shift goes into the slot */
	"	srl	$18, $18, 1\n"
	"	sw	$3, 28($9)\n"
	"mirror_third_colour_done:\n"
	"	andi	$2, $18, 1\n"
	"	bnez	$2, mirror_second_colour_done\n"
	/* BY HAND 19, speed: the shift goes into the slot */
	"	srl	$18, $18, 1\n"
	"	sw	$3, 16($9)\n"
	"mirror_second_colour_done:\n"
	"	andi	$2, $18, 1\n"
	"	bnez	$2, mirror_colours_done\n"
	/* BY HAND 20, speed: the shift goes into the slot */
	"	srl	$18, $18, 1\n"
	"	sw	$3, 4($9)\n"
	"mirror_colours_done:\n"

	/* the third corner's place in the picture; its upper half is not used */
	/* BY HAND 25, the same */
	"	mfc2	$4, $25\n"
	"	mfc2	$5, $26\n"
	"	sra	$4, $4, 5\n"
	/* BY HAND 26, the same */
	"	addi	$4, $4, -1024\n"
	"	negu	$4, $4\n"
	"	andi	$4, $4, 0x7FE\n"
	"	addu	$4, $4, $16\n"
	"	lh	$2, 0($4)\n"
	"	sra	$5, $5, 5\n"
	/* BY HAND 26, the same */
	"	addi	$5, $5, -1024\n"
	"	negu	$5, $5\n"
	"	andi	$5, $5, 0x7FE\n"
	"	addu	$5, $5, $16\n"
	"	lh	$3, 0($5)\n"
	"	sra	$2, $2, 5\n"
	"	andi	$2, $2, 0xFF\n"
	"	sll	$3, $3, 3\n"
	"	andi	$3, $3, 0xFF00\n"
	"	or	$2, $2, $3\n"
	"	sw	$2, 36($9)\n"

	/* from here on for every face, also for one seen from behind */
	"mirror_triangle_done:\n"
	"	andi	$2, $11, 0x1000\n"
	"	beqz	$2, mirror_shadow_done\n"
	/* BY HAND 22, speed: the address of the shadow's triangle goes into the slot */
	"	move	$9, $6\n"
	"	lw	$4, -64($12)\n"
	"	lw	$5, -60($12)\n"
	"	lui	$19, 0x8003\n"
	"	ori	$19, $19, 0x4080\n"
	"	sll	$2, $13, 16\n"
	"	sra	$2, $2, 17\n"
	"	subu	$2, $2, $4\n"
	"	addu	$3, $19, $7\n"
	"	lw	$3, 0($3)\n"
	"	andi	$2, $2, 0xFFFF\n"
	"	negu	$3, $3\n"
	"	sra	$3, $3, 3\n"
	"	addu	$3, $3, $5\n"
	"	sll	$3, $3, 16\n"
	"	or	$13, $2, $3\n"
	"	sll	$2, $14, 16\n"
	"	sra	$2, $2, 17\n"
	"	subu	$2, $2, $4\n"
	"	addu	$3, $19, $10\n"
	"	lw	$3, 0($3)\n"
	"	andi	$2, $2, 0xFFFF\n"
	"	negu	$3, $3\n"
	"	sra	$3, $3, 3\n"
	"	addu	$3, $3, $5\n"
	"	sll	$3, $3, 16\n"
	"	or	$14, $2, $3\n"
	"	sll	$2, $15, 16\n"
	"	sra	$2, $2, 17\n"
	"	subu	$2, $2, $4\n"
	"	addu	$3, $19, $23\n"
	"	lw	$3, 0($3)\n"
	"	andi	$2, $2, 0xFFFF\n"
	"	negu	$3, $3\n"
	"	sra	$3, $3, 3\n"
	"	addu	$3, $3, $5\n"
	"	sll	$3, $3, 16\n"
	"	or	$15, $2, $3\n"
	"	sw	$13, 8($9)\n"
	"	sw	$14, 12($9)\n"
	"	sw	$15, 16($9)\n"
	"	lui	$2, 0x2080\n"
	"	ori	$2, $2, 0x8080\n"
	"	sw	$2, 4($9)\n"
	"	lw	$3, -56($12)\n"
	"	lui	$5, 0x0400\n"
	"	and	$4, $3, $24\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($9)\n"
	"	and	$5, $9, $24\n"
	"	sw	$5, -56($12)\n"
	"	addiu	$6, $6, 20\n"
	"mirror_shadow_done:\n"
	"	addiu	$11, $11, -1\n"
	"	andi	$2, $11, 0xFFF\n"
	/* BY HAND 23, speed: one branch back to the top, with the next face in its slot; without optimisation the compiler makes a branch and two jumps */
	"	bnez	$2, mirror_next_face\n"
	"	addiu	$8, $8, 36\n"

	"mirror_done:\n"
	"	lw	$3, -56($12)\n"
	"	lw	$2, model_shadow_faces\n"
	"	nop\n"
	"	sw	$3, 0($2)\n"
	"	sw	$8, next_triangle_record\n"
	"	sw	$6, NextPrimitive\n"

	/* BY HAND 2, no reason found: the registers are loaded back the same way, perhaps from the places of those 18 locals (1); not proven */
	"	lw	$16, 0($30)\n"
	"	lw	$17, 4($30)\n"
	"	lw	$18, 8($30)\n"
	"	lw	$19, 12($30)\n"
	"	lw	$20, 16($30)\n"
	"	lw	$21, 20($30)\n"
	"	lw	$22, 24($30)\n"
	"	lw	$23, 28($30)\n"
	"	move	$29, $30\n"
	"	lw	$30, 72($29)\n"
	"	addiu	$29, $29, 80\n"
	"	.set reorder");
}
