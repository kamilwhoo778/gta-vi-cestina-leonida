/* Čeština: the Czech texts (obj/cestina.bin, made by `python3 cestina/mk_cestina.py --unpack`) in the payload, once
   for every version's core (cestina.h reads them as cz_pack .. cz_pack_end). */
__asm__(".section .rodata.cestina,\"a\"\n"
        ".balign 16\n"
        ".globl cz_pack\n"
        ".hidden cz_pack\n"
        "cz_pack:\n"
        ".incbin \"obj/cestina.bin\"\n"
        ".globl cz_pack_end\n"
        ".hidden cz_pack_end\n"
        "cz_pack_end:\n"
        ".previous\n");
