/* Draws the gouraud faces of a model with joints, and their shadows.  Called with the entity and the number of faces to draw; negative: all the model
   has of this kind.  entity_pose_draw and ground_shadow_draw (models.c) have set the rest: the model, its next face, the place and the list of its shadow
   (blasto.h), and its points as they stand on the screen, in the scratchpad.
   This is the developers' assembly, by all appearances code of the C compiler that they then tuned by hand; mesh_emit_gt3 and draw_env_mapped are
   copies of it with changes.  Not proven; what speaks for it: the frame is the compiler's without optimisation, with 40 bytes nothing uses, but the
   slots behind the branches are filled, and draw_env_mapped has `addi`, which the compiler never writes, and a move to the GTE that a later load undoes.
   The instruction behind each branch stands in its slot and runs on both ways.
   BY HAND marks the 23 places that look edited by hand, with the likely reason.  How sure: they are what is left when C that follows this function
   step by step is compiled without optimisation; those edits lead from there to every word of it.  So this way is possible, but not proven, and
   the C was written with this code in view.  With optimisation the compiler makes 4, 12, 14, 18, 19 and 23 by itself; 17, a load in a slot, it never makes. */
void mesh_emit_g3(PlayerEntity *entity, int count)
{
	/* $2 to $5	one short value after another; at the start $4 is entity and $5 count
	   $6		primitive: the next free one
	   $7, $10, $23	first_offset, second_offset, third_offset: a corner's place among the points, and in the table of their depths
	   $8		face: the ShadedFace at work
	   $9		triangle: the primitive at work, a POLY_G3 or the POLY_F3 of the shadow
	   $11		faces_left; 0x1000 is added when the model throws a shadow
	   $12		points: the model's points on the screen, in the scratchpad.  The function keeps its own values below them:
			-64 shadow_x, -60 shadow_y, -56 shadow_list, -28 triangle, -24 plain_colour, -20 sort_offset
	   $13, $14, $15	first, second, third: the corners on the screen, y in the upper half
	   $16		not used here (BY HAND 6, left over: one list of registers for the three mesh functions, so $16 and $21 stay free)
	   $17		surface: the height of the water's surface on the screen (100000: no water)
	   $18		camera_side: a bit for each corner, 4, 2 and 1, set when it is on the camera's side of the surface
	   $19		depths: the table of depths, for the shadow; then the first corner's colour
	   $20		camera_below: 7 when the camera is under water, 0 when it is not
	   $21		scroll: loaded, but not used here
	   $22		sorting_table
	   $24		address_mask: the part of a primitive's tag that is an address; $25, the rest of it, is not used */
	asm(".set noreorder\n"
	/* BY HAND 1, no reason found: the frame. Eight registers are saved from $fp up in 80 bytes; the compiler saves the ones it uses from $sp up, in 40.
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

	"	lui	$12, 0x1F80\n"			/* points = getScratchAddr(16) */
	"	ori	$12, $12, 0x0040\n"
	/* plain_colour = entity->tint with its transparency bit, and the code of a POLY_G3 */
	/* BY HAND 3, speed: the two parameters stay in $4 and $5; without optimisation the compiler keeps them in memory */
	"	lw	$2, 640($4)\n"
	"	lui	$3, 0x02FF\n"
	"	ori	$3, $3, 0xFFFF\n"
	"	and	$2, $2, $3\n"
	"	lui	$3, 0x3000\n"
	"	or	$2, $2, $3\n"
	"	sw	$2, -24($12)\n"
	"	lw	$2, 644($4)\n"			/* sort_offset = entity->sort_offset */
	"	nop\n"
	"	sw	$2, -20($12)\n"
	"	lw	$8, next_triangle_record\n"	/* face: where the drawing function before this one stopped */
	"	lw	$17, water_surface_picture_y\n"
	"	lw	$20, eye_beneath_sea\n"		/* -1 or 0 */
	/* BY HAND 7, left over: the movement of the texture; only mesh_emit_gt3 uses it */
	"	lw	$21, picture_scrolls\n"
	"	lw	$22, FrameOt\n"
	"	andi	$20, $20, 7\n"
	"	lui	$24, 0x00FF\n"
	"	ori	$24, $24, 0xFFFF\n"
	/* BY HAND 8, left over: the length part of a tag; nothing reads it */
	"	lui	$25, 0xFF00\n"

	/* faces_left = count, or all the model has: cur_model->face_counts[1] */
	/* BY HAND 3, the count is tested in $5 */
	"	bgez	$5, g3_faces_counted\n"
	/* BY HAND 4, speed: the count goes into the slot */
	"	move	$11, $5\n"			/* in the slot: also for a negative count, which is replaced below */
	"	lw	$2, cur_model\n"
	"	nop\n"
	"	lw	$11, 28($2)\n"
	/* BY HAND 5, speed: the wait for this load stands in front of the label, so that the other way does not wait */
	"	nop\n"
	"g3_faces_counted:\n"
	"	beqz	$11, g3_done\n"
	"	nop\n"
	"	lw	$3, MainGameData\n"		/* its member faces_drawn counts the faces of this frame */
	"	nop\n"
	"	lw	$4, 100($3)\n"
	"	nop\n"
	"	addu	$4, $4, $11\n"
	"	sw	$4, 100($3)\n"

	/* the shadow's place and its list, when the model throws one */
	"	lw	$2, model_shadow_faces\n"
	"	nop\n"
	"	beqz	$2, g3_shadow_known\n"
	"	nop\n"
	"	ori	$11, $11, 0x1000\n"
	"	lw	$5, model_shadow_y\n"
	"	lw	$4, shadow_place_x\n"
	"	lw	$3, 0($2)\n"
	"	sw	$5, -60($12)\n"
	"	sw	$4, -64($12)\n"
	"	sw	$3, -56($12)\n"
	"g3_shadow_known:\n"
	"	lw	$6, NextPrimitive\n"

	"g3_next_face:\n"
	/* the three corners, looked up by their numbers in face->vertices; the first two numbers are read at once */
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
	/* the GTE finds out which side of the face is seen; meanwhile the first normal's x and y are read and the first corner is tested */
	"	mtc2	$13, $12\n"
	"	mtc2	$14, $13\n"
	"	mtc2	$15, $14\n"
	/* BY HAND 9, left over: nothing reads the address of vertex_fog, but its two instructions fill the wait that nclip needs; Sony's gte_nclip has two nops there */
	"	lui	$3, 0x8003\n"			/* vertex_fog, 0x80034440; nothing reads it */
	"	ori	$3, $3, 0x4440\n"
	"	.word	0x4B400006\n"			/* nclip */
	/* BY HAND 10, speed: the first normal's x and y are read while nclip runs, and go to the GTE after it */
	"	lw	$4, 8($8)\n"
	/* camera_side = camera_below, with a corner's bit turned over when the corner is higher on the screen than the surface */
	"	move	$18, $20\n"
	"	sra	$2, $13, 16\n"
	"	subu	$2, $2, $17\n"
	"	sra	$2, $2, 31\n"
	"	andi	$2, $2, 4\n"
	"	xor	$18, $18, $2\n"
	/* BY HAND 11, speed: the side comes straight from the GTE; Sony's gte_stopz goes through memory */
	"	mfc2	$2, $24\n"			/* above 0: seen from the front */
	/* BY HAND 10, the first normal goes to the GTE */
	"	mtc2	$4, $0\n"
	"	blez	$2, g3_seen_from_behind\n"
	/* BY HAND 12, speed: the triangle's address goes into the slot */
	"	move	$9, $6\n"			/* triangle = primitive, in the slot: on both ways */
	/* the second and the third corner's bit */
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

	/* the rest of the normals and the face's colour, for the light */
	/* BY HAND 13, speed: the normals and the colour are read from the face's own address; Sony's macros get an address of their own each */
	"	lwc2	$1, 12($8)\n"
	"	lwc2	$2, 16($8)\n"
	"	lwc2	$3, 20($8)\n"
	"	lwc2	$4, 24($8)\n"
	"	lwc2	$5, 28($8)\n"
	"	lwc2	$6, 32($8)\n"
	"	lui	$5, 0x8003\n"			/* the first corner's depth, from vertex_depths, 0x80034080 */
	"	ori	$5, $5, 0x4080\n"
	"	addu	$4, $7, $5\n"
	"	lw	$3, 0($4)\n"
	"	.word	0x4B18043F\n"			/* ncct: lights the three corners */
	"	sw	$13, 8($9)\n"			/* triangle->x0, y0 and so on, while ncct runs */
	"	sw	$14, 16($9)\n"
	"	sw	$15, 24($9)\n"

	/* the list for this depth: there are 2048, one for every eight steps.  A face with a corner beyond the surface goes 896 steps farther back,
	   any other one 32 forward */
	"	lw	$5, -20($12)\n"
	"	addiu	$2, $18, -7\n"
	"	beqz	$2, g3_distance_known\n"
	/* BY HAND 14, speed: -32 goes into the slot, and a jump over the other value goes away */
	"	addiu	$2, $0, -32\n"			/* in the slot: also when 896 replaces it */
	"	addiu	$2, $0, 896\n"
	"g3_distance_known:\n"
	"	addu	$2, $2, $5\n"
	"	addu	$3, $3, $2\n"
	"	srl	$3, $3, 1\n"
	"	andi	$3, $3, 0x1FFC\n"
	"	addu	$3, $3, $22\n"
	/* the triangle, 6 words long, goes in front of that list */
	"	lw	$2, 0($3)\n"
	"	lui	$5, 0x0600\n"
	"	and	$4, $2, $24\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($9)\n"
	"	and	$5, $9, $24\n"
	"	sw	$5, 0($3)\n"
	"	addiu	$6, $6, 28\n"			/* primitive += sizeof(POLY_G3) */

	"	andi	$2, $11, 0x1000\n"
	"	beqz	$2, g3_shadow_done\n"
	/* BY HAND 15, speed: the triangle's address is kept in the slot */
	"	sw	$9, -28($12)\n"			/* the shadow needs the register for its own triangle; in the slot: also without a shadow */
	"	move	$9, $6\n"
	/* the shadow, a flat triangle.  Each point: half the corner's x and an eighth of its depth, moved to the shadow's place */
	"	lw	$4, -64($12)\n"
	"	lw	$5, -60($12)\n"
	"	lui	$19, 0x8003\n"			/* vertex_depths */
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
	"	sll	$2, $14, 16\n"			/* the second */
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
	"	sll	$2, $15, 16\n"			/* the third */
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
	"	lui	$2, 0x2080\n"			/* the code of a POLY_F3 and a middle grey */
	"	ori	$2, $2, 0x8080\n"
	"	sw	$2, 4($9)\n"
	/* it goes in front of the shadow's own list; it is 4 words long */
	"	lw	$3, -56($12)\n"
	"	lui	$5, 0x0400\n"
	"	and	$4, $3, $24\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($9)\n"
	"	and	$5, $9, $24\n"
	"	sw	$5, -56($12)\n"
	"	lw	$9, -28($12)\n"			/* back to the face's triangle */
	"	addiu	$6, $6, 20\n"			/* primitive += sizeof(POLY_F3) */
	"g3_shadow_done:\n"

	/* the lit colours of the corners, from the GTE */
	/* BY HAND 16, no reason found: the first colour takes a way through $19; Sony's gte_strgb3_g3 stores it like the other two */
	"	mfc2	$19, $20\n"
	"	swc2	$21, 12($9)\n"
	"	sw	$19, 4($9)\n"
	"	swc2	$22, 20($9)\n"
	/* a corner beyond the surface gets the plain colour instead; the third corner's bit is the lowest */
	"	andi	$2, $18, 7\n"
	"	xori	$2, $2, 7\n"
	"	beqz	$2, g3_colours_done\n"
	/* BY HAND 17, speed: the plain colour is loaded in the slot; the nop that waited for it has stayed */
	"	lw	$3, -24($12)\n"			/* plain_colour, in the slot: also when no corner needs it */
	"	nop\n"
	"	andi	$2, $18, 1\n"
	"	bnez	$2, g3_third_colour_done\n"
	/* BY HAND 18, speed: the shift goes into the slot */
	"	srl	$18, $18, 1\n"			/* in the slot: the next corner's bit, on both ways */
	"	sw	$3, 20($9)\n"
	"g3_third_colour_done:\n"
	"	andi	$2, $18, 1\n"
	"	bnez	$2, g3_second_colour_done\n"
	/* BY HAND 19, speed: the shift goes into the slot */
	"	srl	$18, $18, 1\n"
	"	sw	$3, 12($9)\n"
	"g3_second_colour_done:\n"
	"	andi	$2, $18, 1\n"
	"	bnez	$2, g3_colours_done\n"
	/* BY HAND 20, speed: the shift goes into the slot */
	"	srl	$18, $18, 1\n"
	"	sw	$3, 4($9)\n"
	"g3_colours_done:\n"

	/* BY HAND 21, speed: the end of the loop is written a second time here, which saves a jump to the first one */
	"	addiu	$11, $11, -1\n"
	"	andi	$2, $11, 0xFFF\n"		/* the count without the shadow's bit */
	"	bnez	$2, g3_next_face\n"
	"	addiu	$8, $8, 36\n"			/* face++, in the slot: also for the last face */
	"	j	g3_done\n"
	"	nop\n"

	/* a face seen from behind: only its shadow, with the same steps as above */
	"g3_seen_from_behind:\n"
	"	andi	$2, $11, 0x1000\n"
	"	beqz	$2, g3_hidden_shadow_done\n"
	/* BY HAND 22, speed: the triangle's address goes into the slot */
	"	move	$9, $6\n"			/* a second time */
	"	lw	$4, -64($12)\n"
	"	lw	$5, -60($12)\n"
	"	lui	$19, 0x8003\n"
	"	ori	$19, $19, 0x4080\n"
	"	sll	$2, $13, 16\n"			/* the first point */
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
	"	sll	$2, $14, 16\n"			/* the second */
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
	"	sll	$2, $15, 16\n"			/* the third */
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
	"	lui	$2, 0x2080\n"			/* its code and colour */
	"	ori	$2, $2, 0x8080\n"
	"	sw	$2, 4($9)\n"
	"	lw	$3, -56($12)\n"			/* its place in the shadow's list */
	"	lui	$5, 0x0400\n"
	"	and	$4, $3, $24\n"
	"	or	$4, $4, $5\n"
	"	sw	$4, 0($9)\n"
	"	and	$5, $9, $24\n"
	"	sw	$5, -56($12)\n"
	"	addiu	$6, $6, 20\n"
	"g3_hidden_shadow_done:\n"
	"	addiu	$11, $11, -1\n"
	"	andi	$2, $11, 0xFFF\n"
	/* BY HAND 23, speed: one branch back to the top, with the next face in its slot; without optimisation the compiler makes a branch and two jumps */
	"	bnez	$2, g3_next_face\n"
	"	addiu	$8, $8, 36\n"

	/* What the next drawing function goes on with: the shadow's list, the next face and the next free primitive.  The list is written without a
	   test: for a model without a shadow that is a write to address 0. */
	"g3_done:\n"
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
