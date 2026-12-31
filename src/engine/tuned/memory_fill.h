/* Fills `size` bytes with the low byte of `value`: single bytes up to a word boundary, then whole words, then the bytes that are left.
   Faster than Sony's memset, which writes one byte at a time.
   The instruction behind each branch stands in its slot and runs on both ways.  Two of the loops start in such a slot.
   A size of 0 is only safe when the destination stands on a word boundary.
   This is the developers' assembly, by all appearances code of the C compiler that they then tuned by hand.  Not proven.
   BY HAND marks what looks edited by hand, with the likely reason.  How sure: C that goes the same way, compiled with the file's optimisation, gives
   all the other words in this order, with other register numbers.  Two things could look edited but do not count: the compiler also puts the last
   `or` of the word into a slot, and it also leaves the `nop` behind the bgez. */
void memory_fill(void *destination, int value, int size)
{
	/* $4 destination, $5 value, $6 size, $8 the value in all four bytes, $9 how many are left to write
	   BY HAND 1, no reason found: the registers.  The compiler takes $2, $3 and $7 before $8 and $9; here they stay free */
	asm(".set noreorder\n"
	"	andi	$5, $5, 0xFF\n"
	"	move	$8, $5\n"
	"	sll	$8, $8, 8\n"
	"	or	$8, $8, $5\n"
	"	sll	$8, $8, 8\n"
	"	or	$8, $8, $5\n"
	"	sll	$8, $8, 8\n"
	/* BY HAND 2, left over: two constants; nothing reads $10 and $11.  With optimisation the compiler throws such constants away */
	"	li	$10, -1\n"
	"	li	$11, -4\n"

	/* up to the first word boundary, but not more than `size` */
	"	andi	$9, $4, 3\n"
	"	beqz	$9, whole_words\n"
	"	or	$8, $8, $5\n"
	"	negu	$9, $9\n"
	"	addiu	$9, $9, 4\n"
	"	subu	$6, $6, $9\n"
	"	bgez	$6, first_bytes\n"
	"	nop\n"
	"	addu	$9, $9, $6\n"
	"	move	$6, $0\n"
	"first_bytes:\n"
	"	sb	$8, 0($4)\n"
	"	addiu	$9, $9, -1\n"
	"	bnez	$9, first_bytes\n"
	"	addiu	$4, $4, 1\n"

	"whole_words:\n"
	"	srl	$9, $6, 2\n"
	"	beqz	$9, last_bytes\n"
	/* BY HAND 3, speed: the loop starts in the branch's slot; the compiler puts a nop there, and the loop behind it */
	"next_word:\n"
	"	addiu	$9, $9, -1\n"
	"	sw	$8, 0($4)\n"
	"	bnez	$9, next_word\n"
	"	addiu	$4, $4, 4\n"

	"last_bytes:\n"
	"	andi	$9, $6, 3\n"
	"	beqz	$9, filled\n"
	/* BY HAND 4, speed: the same */
	"next_byte:\n"
	"	addiu	$9, $9, -1\n"
	"	sb	$8, 0($4)\n"
	"	bnez	$9, next_byte\n"
	"	addiu	$4, $4, 1\n"
	"filled:\n"
	"	.set reorder");
}
