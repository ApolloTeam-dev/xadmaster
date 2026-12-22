/* First code of a Shell tool: string constants may come before the functions
   in a tool's own object, so the program must not start there. ENTRY is the
   assembler name of the tool's start function. */
#define STR2(x) #x
#define STR(x) STR2(x)
__asm__(".text\n\tjra " STR(ENTRY));
