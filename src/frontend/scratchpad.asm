; scratchpad.asm -- the GP engine's name for the PlayStation's 1 KB scratchpad.
; The gp_arg macros (engine.h) reach the arguments of a script call by it.
; It has no storage, so this file adds no bytes to the program.
                section .rdata
scratchpad      equ     $1F800000
                xdef    scratchpad
