/* Čeština (this fork): every text of the game in Czech. Included by vipatch.c after live_code.h.

   The texts are DANOdre's Czech translation (github.com/DANOdre/cestiny), keyed by the game's 32-bit label hashes, as
   the PS5 payload of their release ps5-experimentalni-20261229 carries them (cestina/mk_cestina.py takes them out of it).
   They are built into this payload (cestina/blob.c, obj/cestina.bin).

   How they get into the game:
   1. own_tick, right after the own block is there and before the tab's lines go in: cz_own_ready() writes the lookup
      code (cestina/cz_lookup.asm) to CZ_CODE_RVA and has the game map one more block of its own memory for the table
      (the own block's loader, own_load with g_ol_size: no MAP_FIXED, read and write only, wherever the kernel puts it).
   2. The LEONIDA tab's names code, which the game's text lookup jumps to, starts with a jump to that code: a label in
      the Czech table gets its Czech text object, any other one goes on to Leonida's labels and the game as before.
      Leonida's own rows and messages stay English.
   3. Once the tab is in, cz_tick() fills the table (hashes, text objects with the label area's vtable, texts) and only
      then sets CZ_REGION. Texts the game already holds (UI texts made before, held_text.h) get the Czech string too.
   R3 + D-pad Down switches between Czech and English; the choice is kept in /data/leonida-ee/cestina.txt (1 or 0). */
#ifndef LEONIDA_CESTINA_H
#define LEONIDA_CESTINA_H
#include "data_radio.h"

#define CZ_CODE_RVA   0xE826000u                 /* own memory block, cestina/cz_lookup.asm (caves.map) */
#define CZ_STATE_RVA  0xE826100u                 /* struct cz_state */
#define CZ_LABELS_RVA 0xE806400u                 /* the tab's label area: {u64 count, {u64 hash, u64 object}...} */
#define CZ_FILE       DIR_ "/cestina.txt"
#define CZ_MAGIC      0x31414e4954534543ull      /* "CESTINA1" */
#define CZ_COMBO      0x00004400u                /* PAD0 + 0x30 held bits: R3 0x400, D-pad Down 0x4000 */

struct cz_state { uint64_t region; uint32_t on, n; uint64_t mapped, size, magic; uint32_t crc, ready; };
_Static_assert(sizeof(struct cz_state) == 48 && offsetof(struct cz_state, on) == 8, "cz_lookup.asm: CZ_REGION +0, CZ_ON +8");

extern const uint8_t cz_pack[], cz_pack_end[];  /* cestina/blob.c: obj/cestina.bin */
/* cestina/cz_lookup.asm at CZ_CODE_RVA */
static const char CZ_CODE_HEX[] =
    "4c8b15f90000004d85d2743b833df5000000007432515231c9418b1239d173258d0411d1e8458b5c82104439de740b72058d4801ebe689c2ebe2"
    "48c1e004490342085a59c35a594c8d15b203feffe9b427ffff";

static uint64_t g_cz_mapped;                     /* the table's block in the game, 0 = none */
static int g_cz_ready, g_cz_failed, g_cz_on = -1, g_cz_want = 1, g_cz_combo, g_cz_told;
static int g_cz_code_ok;                         /* the lookup code is at CZ_CODE_RVA: the tab's names code may jump there */
static uint64_t *g_cz_orig;                      /* the English string of each held text that got a Czech one, by index */

static uint32_t cz_n(void) { uint32_t n; memcpy(&n, cz_pack + 4, 4); return n; }
static uint32_t cz_nb(void) { uint32_t n; memcpy(&n, cz_pack + 8, 4); return n; }
static uint32_t cz_crc(void) { uint32_t n; memcpy(&n, cz_pack + 12, 4); return n; }
static const uint32_t *cz_hashes(void) { return (const uint32_t *)(const void *)(cz_pack + 16); }
static const uint32_t *cz_offs(void) { return cz_hashes() + cz_n(); }
static const uint8_t *cz_text(void) { return (const uint8_t *)(cz_offs() + cz_n()); }
static int cz_pack_ok(void) {
    return cz_pack_end - cz_pack >= 16 && !memcmp(cz_pack, "CZT1", 4) &&
           (uint64_t)(cz_pack_end - cz_pack) == 16 + 8ull * cz_n() + cz_nb() && cz_n() > 0;
}
/* the table's layout in the game: header, hashes, objects, texts */
static uint64_t cz_objs_off(void) { return (16 + 4ull * cz_n() + 15) & ~15ull; }
static uint64_t cz_text_off(void) { return cz_objs_off() + 16ull * cz_n(); }
static uint64_t cz_size(void) { return (cz_text_off() + cz_nb() + 0x3FFF) & ~0x3FFFull; }
static int cz_find(uint32_t h) {
    const uint32_t *hs = cz_hashes();
    uint32_t lo = 0, hi = cz_n();
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (hs[mid] == h) return (int)mid;
        if (h < hs[mid]) hi = mid; else lo = mid + 1;
    }
    return -1;
}
static int cz_wanted(void) {
    FILE *f = fopen(CZ_FILE, "r");
    int c = f ? fgetc(f) : '1';
    if (f) fclose(f);
    return c != '0';
}
static void cz_save(int on) {
    FILE *f = fopen(CZ_FILE, "w");
    if (!f) { lg("Čeština: %s not written", CZ_FILE); return; }
    fputs(on ? "1\n" : "0\n", f);
    fclose(f);
}
static void cz_new_game(void) {
    g_cz_mapped = 0; g_cz_ready = g_cz_failed = g_cz_combo = g_cz_told = 0; g_cz_on = -1;
    g_cz_want = cz_wanted();
    if (g_cz_orig) memset(g_cz_orig, 0, sizeof *g_cz_orig * cz_n());
}

/* own_tick, with the own block there and before any group is applied (the loader needs the pad site free) */
static void cz_own_ready(void) {
    uint8_t code[sizeof CZ_CODE_HEX / 2];
    struct cz_state st;
    int n = hexb(CZ_CODE_HEX, code, sizeof code);
    g_cz_code_ok = 0;
    if (phys_rw(g_base + CZ_STATE_RVA, &st, sizeof st, 0)) { lg("Čeština: state not readable: off, and the tab with it"); g_cz_failed = 1; return; }
    if (!cz_pack_ok()) {                                /* the code alone, CZ_REGION 0: the names code goes on as before */
        lg("Čeština: the built-in texts are damaged: off");
        memset(&st, 0, sizeof st);
        g_cz_code_ok = !phys_rw(g_base + CZ_STATE_RVA, &st, sizeof st, 1) && !phys_rw(g_base + CZ_CODE_RVA, code, (size_t)n, 1);
        g_cz_failed = 1; return;
    }
    if (st.magic == CZ_MAGIC && st.mapped && st.size == cz_size()) {   /* an earlier run in this game made the block */
        uint32_t head = 0;
        if (!proc_rw(g_pid, st.mapped, &head, 4, 0)) {
            g_cz_mapped = st.mapped;
            g_cz_ready = st.ready && st.region == st.mapped && st.crc == cz_crc() && head == cz_n();
            lg("Čeština: table block already in the game at %llx%s", (unsigned long long)st.mapped, g_cz_ready ? ", filled" : "");
        }
    }
    if (!g_cz_mapped) memset(&st, 0, sizeof st);
    if (!g_cz_ready) { st.region = 0; st.ready = 0; }
    st.on = g_cz_want;
    /* the code first, the state (CZ_REGION 0 = off) with it: the names code may jump here as soon as the tab is in */
    if (phys_rw(g_base + CZ_STATE_RVA, &st, sizeof st, 1) || phys_rw(g_base + CZ_CODE_RVA, code, (size_t)n, 1)) {
        lg("Čeština: code write failed: off, and the tab with it"); g_cz_failed = 1; return;
    }
    g_cz_code_ok = 1;
    if (g_cz_mapped) return;
    uint64_t mm = own_mmap(g_pid), r = 0, size = cz_size();
    if (!mm) { lg("Čeština: libkernel's mmap not found: off"); g_cz_failed = 1; return; }
    lg_step("Čeština: table block by the pad thread now");
    g_ol_size = (uint32_t)size;
    int lr = own_load(g_pid, g_base, mm, PROT_READ | PROT_WRITE, &r);
    g_ol_size = 0;
    if (lr || !r || (int64_t)r < 0 || (r & 0x3FFF)) {
        lg("Čeština: table block not made (rc %d, %llx): off", lr, (unsigned long long)r);
        g_cz_failed = 1; return;
    }
    g_cz_mapped = r;
    st.mapped = r; st.size = size; st.magic = CZ_MAGIC; st.n = cz_n(); st.crc = 0;
    if (phys_rw(g_base + CZ_STATE_RVA, &st, sizeof st, 1)) { lg("Čeština: state write failed: off"); g_cz_failed = 1; return; }
    lg("Čeština: table block %llx..%llx (%llu KB)", (unsigned long long)r, (unsigned long long)(r + size), (unsigned long long)(size >> 10));
}

/* the held UI texts with a label of the table: Czech string on, the English one back off (game stopped for the writes) */
static void cz_held(int on) {
#if HAS_RADIO
    struct cz_text { uint64_t vt; uint16_t owners; uint8_t a[6]; uint64_t str, b[2]; uint32_t key; uint8_t kind, c[2], flags; };
    _Static_assert(sizeof(struct cz_text) == 0x30, "held_text.h's struct");
    struct { uint64_t at; uint32_t size, count; uint64_t used[2]; } p = { 0 };
    static struct cz_text t[256];
    static struct { uint64_t at, from, to; } w[1024];
    uint64_t pool = 0, text = g_cz_mapped + cz_text_off();
    int nw = 0, moved = 0;
    if (!g_cz_orig && !(g_cz_orig = calloc(cz_n(), sizeof *g_cz_orig))) return;
    if (phys_rw(g_base + HELD_TEXTS, &pool, 8, 0) || !pool || phys_rw(pool, &p, sizeof p, 0) || !p.at || p.at & 7 ||
        p.size != sizeof *t || p.count > 0x10000) { lg("Čeština: the game's pool of texts is not as we know it: texts on screen change when reopened"); return; }
    for (uint32_t i = 0, k; i < p.count && nw < 1024; i += k) {
        k = p.count - i < 256 ? p.count - i : 256;
        if (phys_rw(p.at + (uint64_t)i * sizeof *t, t, k * sizeof *t, 0)) return;
        for (uint32_t j = 0; j < k && nw < 1024; j++) {
            const struct cz_text *x = &t[j];
            if (x->vt != g_base + HELD_TEXT_VT || !x->owners || !(x->flags & 4)) continue;
            int idx = cz_find(x->key);
            if (idx < 0) continue;
            uint64_t cz = text + cz_offs()[idx];
            if (on && x->str != cz) { g_cz_orig[idx] = x->str; w[nw].from = x->str; w[nw].to = cz; }
            else if (!on && x->str == cz && g_cz_orig[idx]) { w[nw].from = cz; w[nw].to = g_cz_orig[idx]; }
            else continue;
            w[nw++].at = p.at + (uint64_t)(i + j) * sizeof *t;
        }
    }
    if (!nw || game_stop()) return;
    for (int i = 0; i < nw; i++) {
        uint64_t s = 0;
        if (!phys_rw(w[i].at + 0x10, &s, 8, 0) && s == w[i].from) moved += !phys_rw(w[i].at + 0x10, &w[i].to, 8, 1);
    }
    game_cont();
    lg("Čeština: %d held texts of the game now %s", moved, on ? "Czech" : "English");
#else
    (void)on;
#endif
}
static void cz_set(int on) {
    uint32_t v = (uint32_t)on;
    if (phys_rw(g_base + CZ_STATE_RVA + 8, &v, 4, 1)) { lg("Čeština: switch not written"); return; }
    g_cz_on = on;
    cz_held(on);
}

/* game_loop, once a second: fill the table once the tab (and with it the names code and the label vtable) is in */
static void cz_tick(void) {
    static uint8_t buf[0x10000];
    if (g_cz_failed || !g_cz_mapped || !g_tab_ready || own_gone(g_pid)) return;
    if (g_cz_ready) {
        if (g_cz_on < 0) {
            cz_set(g_cz_want);
            if (!g_cz_told++ && g_cz_want) notify("Čeština zapnuta. R3 + D-pad dolů ji vypne a zapne. Menu, které už je na obrazovce, otevřete znovu.");
        }
        return;
    }
    uint64_t obj = 0, vt = 0, R = g_cz_mapped, n = cz_n();
    if (phys_rw(g_base + CZ_LABELS_RVA + 16, &obj, 8, 0) || !obj || phys_rw(obj, &vt, 8, 0) || !vt) {
        lg("Čeština: the tab's label objects are not readable: off"); g_cz_failed = 1; return;
    }
    lg_step("Čeština: filling the table");
    int64_t t0 = now_ms();
    struct { uint32_t n, z; uint64_t objs; } head = { (uint32_t)n, 0, R + cz_objs_off() };
    int bad = proc_rw(g_pid, R, &head, sizeof head, 1) || proc_rw(g_pid, R + 16, (void *)cz_hashes(), 4 * n, 1);
    for (uint64_t i = 0; i < n && !bad; ) {           /* the text objects {vtable, text}, 4096 at a time */
        uint64_t k = n - i < sizeof buf / 16 ? n - i : sizeof buf / 16, *o = (uint64_t *)(void *)buf;
        for (uint64_t j = 0; j < k; j++) { o[2 * j] = vt; o[2 * j + 1] = R + cz_text_off() + cz_offs()[i + j]; }
        bad = own_gone(g_pid) || proc_rw(g_pid, R + cz_objs_off() + 16 * i, buf, 16 * k, 1);
        i += k;
    }
    for (uint64_t o = 0; o < cz_nb() && !bad; o += sizeof buf) {
        uint64_t k = cz_nb() - o < sizeof buf ? cz_nb() - o : sizeof buf;
        bad = own_gone(g_pid) || proc_rw(g_pid, R + cz_text_off() + o, (void *)(cz_text() + o), k, 1);
    }
    uint32_t back[4] = { 0 };
    if (!bad) bad = proc_rw(g_pid, R + 16, back, sizeof back, 0) || memcmp(back, cz_hashes(), sizeof back);
    if (bad) { if (!own_gone(g_pid)) lg("Čeština: table write failed: off"); g_cz_failed = 1; return; }
    uint32_t done[2] = { cz_crc(), 1 };
    if (phys_rw(g_base + CZ_STATE_RVA + 40, done, 8, 1) || phys_rw(g_base + CZ_STATE_RVA, &R, 8, 1)) {
        lg("Čeština: state write failed: off"); g_cz_failed = 1; return;
    }
    g_cz_ready = 1;
    lg("Čeština: %u texts in the game (%lld ms)", (unsigned)n, (long long)(now_ms() - t0));
}
/* game_loop, every 50 ms: R3 + D-pad Down switches */
static void cz_pad(void) {
    uint32_t h = 0;
    if (!g_cz_ready || g_cz_on < 0 || phys_rw(g_base + PAD0 + 0x30, &h, 4, 0)) return;
    int combo = (h & CZ_COMBO) == CZ_COMBO;
    if (combo && !g_cz_combo) {
        g_cz_want = !g_cz_on;
        cz_set(g_cz_want);
        cz_save(g_cz_want);
        notify(g_cz_want ? "Čeština zapnuta. Menu, které už je na obrazovce, otevřete znovu." : "Čeština vypnuta (R3 + D-pad dolů ji zapne).");
    }
    g_cz_combo = combo;
}
#endif
