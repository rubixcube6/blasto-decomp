/* gp_thread: the script thread that runs now, held in the register $s7 all the time.  The game keeps $s7 for it alone: no function
   saves or restores it, and every file that includes this header leaves the register alone.  A script native leaves its answer in gp_thread->result. */
#ifndef GPVM_H
#define GPVM_H
register struct GpThread *gp_thread asm("s7");
#endif
