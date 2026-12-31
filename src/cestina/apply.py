#!/usr/bin/env python3
"""Put Čeština into a Leonida checkout (run from the repository root on a fresh upstream tag).

The Czech parts themselves (src/cestina/, src/cestina.h) are copied in by the workflow; this makes the few edits in
Leonida's own files. Every edit is found by its text: when one is not there (Leonida changed that place), it stops
with an error and nothing is built, so no broken file goes out.
"""
import re
import sys
from pathlib import Path

EDITS = {
    "src/vipatch.c": [
        ("static int own_load(pid_t pid, uint64_t base, uint64_t mm, uint32_t prot, uint64_t *res) {\n"
         "    uint8_t cave[sizeof OL_HEX / 2], cur[sizeof cave], site[7];\n"
         "    int n = hexb(OL_HEX, cave, sizeof cave);\n",
         "static uint32_t g_ol_size;   /* Čeština (cestina.h): 0 = the own block; else a block of this size, no MAP_FIXED, wherever the kernel puts it */\n"
         "static int own_load(pid_t pid, uint64_t base, uint64_t mm, uint32_t prot, uint64_t *res) {\n"
         "    uint8_t cave[sizeof OL_HEX / 2], cur[sizeof cave], site[7], plain[sizeof cave];\n"
         "    int n = hexb(OL_HEX, cave, sizeof cave);\n"
         "    memcpy(plain, cave, sizeof cave);\n"
         "    if (g_ol_size) {                                   /* mov esi, OWN_SZ -> the size; mov ecx, 0x5012 -> MAP_ANON | MAP_PRIVATE */\n"
         "        int sz = 0, fl = 0;\n"
         "        for (int i = 0; i + 5 <= n; i++) {\n"
         "            if (!sz && cave[i] == 0xbe && !memcmp(cave + i + 1, \"\\x00\\x00\\x04\\x00\", 4)) { memcpy(cave + i + 1, &g_ol_size, 4); sz = 1; }\n"
         "            else if (!fl && cave[i] == 0xb9 && !memcmp(cave + i + 1, \"\\x12\\x50\\x00\\x00\", 4)) { memcpy(cave + i + 1, \"\\x02\\x10\\x00\\x00\", 4); fl = 1; }\n"
         "        }\n"
         "        if (!sz || !fl) { lg(\"Own block: the loader's code is not as Čeština knows it\"); return OWN_NEVER; }\n"
         "    }\n"),
        ("if (cur[i] && cur[i] != cave[i]) { lg(\"Own block: loader cave %x not free\"",
         "if (cur[i] && cur[i] != cave[i] && cur[i] != plain[i]) { lg(\"Own block: loader cave %x not free\""),
        ("#include \"live_code.h\"\n", "#include \"live_code.h\"\n#include \"cestina.h\"\n"),
        ("    g_own_pending = 0; g_own_last_n = -1;\n    int ng = sizeof GROUPS",
         "    g_own_pending = 0; g_own_last_n = -1;\n"
         "    if (g_own) cz_own_ready();                          /* before the tab's lines: its names code jumps to Čeština's code */\n"
         "    if (g_own_gone) return;\n    int ng = sizeof GROUPS"),
        ("        if (g->l == g_names && st == S_ORIG) {\n",
         "        if (g->l == g_names && st == S_ORIG && !g_cz_code_ok) {   /* its names code would jump to nothing */\n"
         "            lg(\"LEONIDA tabs skipped (Čeština's lookup code is not in the own block)\");\n"
         "            tab_why = \"its text code could not be written\";\n"
         "            bad++; continue;\n"
         "        }\n"
         "        if (g->l == g_names && st == S_ORIG) {\n"),
        ("    memset(g_guard_told, 0, sizeof g_guard_told);\n",
         "    cz_new_game();\n    memset(g_guard_told, 0, sizeof g_guard_told);\n"),
        ("        fov_tick();\n        if (g_own_gone) break;              /* it closed while a row was switched */\n",
         "        fov_tick();\n        if (g_own_gone) break;              /* it closed while a row was switched */\n"
         "        cz_tick();\n        if (g_own_gone) break;              /* it closed while the Czech table was written */\n"),
        ("            nc_pad();\n", "            nc_pad();\n            cz_pad();\n"),
    ],
    "src/Makefile": [
        ("obj/row_pics.o $(BEARSSL_O)", "obj/row_pics.o obj/cestina_blob.o $(BEARSSL_O)"),
        ("rowpics -type f", "rowpics cestina -type f"),
        ("define game_rules\n",
         "# Čeština: the Czech game texts, once for all versions (cestina.h)\n"
         "obj/cestina.bin: cestina/cestina.bin.gz cestina/mk_cestina.py\n\tmkdir -p $(@D)\n\tpython3 cestina/mk_cestina.py --unpack $< $@\n\n"
         "obj/cestina_blob.o: cestina/blob.c obj/cestina.bin\n\t$(CC) $(CFLAGS) -c -o $@ cestina/blob.c\n\ndefine game_rules\n"),
    ],
}
CAVES = ("own    | 0xE826000 | 0xE826100   | Cestina                |          | cestina/cz_lookup.asm: the game's text lookup asks the Czech table first\n"
         "own    | 0xE826100 | 0xE826130   | Cestina                |          | state (cestina.h struct cz_state)\n")
NAMES_OLD, NAMES_NEW = '", "4c8d15f9dbfeff458b1a', '", "e9fbd700009090458b1a'


def edit(path, old, new):
    p = Path(path)
    t = p.read_text(encoding="utf-8")
    if t.count(old) != 1:
        sys.exit(f"{path}: the place for Čeština is not there ({t.count(old)} times): {old[:70]!r}")
    p.write_text(t.replace(old, new), encoding="utf-8", newline="\n")


def main():
    for path, edits in EDITS.items():
        for old, new in edits:
            edit(path, old, new)
    caves = Path("src/caves.map")
    t = caves.read_text(encoding="utf-8")
    if "| Cestina " not in t:
        caves.write_text(t.rstrip("\n") + "\n" + CAVES, encoding="utf-8", newline="\n")
    for tab in sorted(Path("src/game").glob("*/data_tab.h")):
        names = re.search(r'\{0xe818800, \d+, "0+", "4c8d15f9dbfeff', tab.read_text(encoding="utf-8"))
        if not names:
            sys.exit(f"{tab}: the tab's names code is not the one Čeština knows")
        edit(tab, NAMES_OLD, NAMES_NEW)
    print("Čeština is in")


if __name__ == "__main__":
    main()
