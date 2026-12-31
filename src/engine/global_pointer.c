/* global_pointer.c: the program's $gp, kept at start-up for the callbacks. */

/* Puts the program's $gp back at the start of each callback.  Both functions
 * are written in assembly because C cannot name the $gp register; Sony's own
 * code does it the same way. */
void restore_global_pointer(void)
{
    asm volatile("lw $gp,programGp");
}

/* Keeps the program's $gp at start-up; it also returns $sp, which no caller uses. */
int save_global_pointer(void)
{
    asm volatile(
        "sw $gp,programGp\n"
        "move $2,$sp");
}
