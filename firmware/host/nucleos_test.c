/* #12 fase 3: el reparto de las pistas entre los dos núcleos. Con cualquier reparto el audio es el mismo, muestra por
 * muestra (cada pista se corta solo en sus eventos); por la carga medida se mueve poco (no brinca con el ruido) y
 * deja más parejos los dos núcleos. En la Mac todo corre en un hilo: la medida es de mentiras (L: los sintes pesan
 * 15 veces lo que la percusión; antes de la mezcla, cada núcleo es lo suyo más sus pistas) */
#include <stdio.h>
#include <string.h>
#include "fg_box.h"
static fg_box_t B;
static uint8_t VMEM[100000];
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
uint32_t fg_now(void) { return 0; }
static int fake;
static const uint32_t L[8] = {20, 20, 20, 20, 300, 300, 300, 300};
static int bad;
static uint32_t hash;
static double acc;
static void run(unsigned ms)
{
    static int32_t o[2 * FG_BLOCK];
    for (unsigned i = 0; i < ms; i++) {
        B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0;
        while (acc >= FG_BLOCK) {
            acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK); for (unsigned k = 0; k < 2 * FG_BLOCK; k++) hash = (hash ^ (uint32_t)o[k]) * 16777619u;
            if (fake) {
                uint32_t p0 = 200, p1 = 30;                /* (lo que no es de las pistas: la mezcla y el secuenciador van en el 0) */
                for (unsigned t = 0; t < 8; t++) { B.t_trk[t] = L[t]; if ((B.on_c1 >> t) & 1u) p1 += L[t]; else p0 += L[t]; }
                B.t_pre0 = p0; B.t_pre1 = p1;
            }
        }
        fg_box_idle(&B);
    }
}
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "bien " : "FALLA", what); bad += !c; }
static uint32_t song(unsigned mode, uint32_t ticks, uint32_t *moves, unsigned *mask)
{
    acc = 0;
    fg_box_init(&B, VMEM, 240, 240, 4, 9);
    B.c1_mode = (uint8_t)mode; B.blk_ticks = ticks;
    run(300);
    fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0);
    hash = 2166136261u;
    for (unsigned k = 0; k < 4; k++) { while (B.sel != 4 + k) { fg_box_enc(&B, FE_SELECT, 1); run(5); } fg_box_enc(&B, FE_ALGO, 1); run(4000); }
    if (moves) *moves = B.c1_moves;
    if (mask) *mask = B.on_c1;
    return hash;
}

int main(void)
{
    uint32_t mv = 0; unsigned mk = 0;
    uint32_t h1 = song(1, 0, 0, 0), h2 = song(2, 0, 0, 0);
    printf("      huella por familia %08x, otro reparto en cada bloque %08x\n", h1, h2);
    ok(h1 == h2, "con cualquier reparto suena igual, muestra por muestra");
    uint32_t T = 2000u;                                    /* (un bloque de mentiras; la medida de verdad es 0: no baja las voces) */
    fake = 1;
    uint32_t f1 = song(1, T, 0, &mk);
    unsigned fam = mk;
    uint32_t f0 = song(0, T, &mv, &mk);
    printf("      por familia: núcleo 1 = %02x; por la carga: %02x, %u cambios en 16 s; antes de la mezcla %u / %u\n", fam, mk, mv, B.t_pre0, B.t_pre1);
    ok(f0 == f1, "por la carga suena igual que por familia");
    ok(fam == 0xF0u, "por familia: los sintes en el núcleo 1, como siempre");
    ok(mv >= 1u && mv <= 8u, "por la carga se mueve, pero poco (cada 256 bloques como mucho, y solo si gana)");
    uint32_t hi = B.t_pre0 > B.t_pre1 ? B.t_pre0 : B.t_pre1, lo = B.t_pre0 > B.t_pre1 ? B.t_pre1 : B.t_pre0;
    ok(hi - lo <= T / 32u + hi / 4u, "y deja los dos núcleos parejos");
    printf(bad ? "FALLAS: %d\n" : "todo bien\n", bad);
    return bad != 0;
}
