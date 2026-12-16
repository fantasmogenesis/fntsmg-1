/* AUDIO USB (GLO pág. 5): la página sale solo con las 8 pistas por USB, la app la lee y la cambia (AJUSTE 1), se guarda
 * con los ajustes del aparato, y por USB cada pista sale con su SAT y su FILTRO */
#include <stdio.h>
#include <string.h>
#include "fg_box.h"
#include "fg_mix.h"
static fg_box_t B;
static uint8_t VMEM[100000];
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
uint32_t fg_now(void) { return 0; }
static uint8_t R[64]; static unsigned RN;
static int sx(const uint8_t *p, unsigned n) { if (n <= sizeof R) { memcpy(R, p, n); RN = n; } return 0; }
static uint8_t DEV[16]; static unsigned DEVN;
static int sw(unsigned slot, const void *d, uint32_t n) { if (slot == FBX_DEV_SLOT && n <= sizeof DEV) { memcpy(DEV, d, n); DEVN = n; } return 0; }
static int ajuste(unsigned which, int v)               /* AJUSTE: el valor que contesta, -1 si no BIEN */
{
    static unsigned id = 1;
    uint8_t m[6] = {0x40, (uint8_t)(id++ & 127u), (uint8_t)which, v >= 0, (uint8_t)((v + 8192) & 127), (uint8_t)((v + 8192) >> 7)};
    RN = 0; fg_box_sysex(&B, m, v >= 0 ? 6u : 4u);
    if (RN < 10 || R[6] != 0) return -1;
    return (int)(R[7] | R[8] << 7) - 8192;
}
static double energia(unsigned t, unsigned bloques)
{
    static int32_t o[2 * FG_BLOCK]; double e = 0;
    for (unsigned k = 0; k < bloques; k++) {
        B.now++; fg_box_tick(&B, B.now); fg_box_audio(&B, o, FG_BLOCK);
        for (unsigned i = 0; i < FG_BLOCK; i++) e += (double)B.trk[t][i] * B.trk[t][i];
    }
    return e;
}
int main(void)
{
    int bad = 0; char o[16]; unsigned pn, np;
    fg_box_init(&B, VMEM, 240, 240, 4, 1); B.sysex_out = sx; B.store_write = sw; fg_box_boot(&B);
    fg_box_button(&B, FB_GLO, 1); fg_box_button(&B, FB_GLO, 0);
    fbx_page_tag(&B, o, sizeof o, &pn, &np);
    printf("sin las 8 pistas por USB: GLO tiene %u páginas, AJUSTE 1 -> %d\n", np, ajuste(1, -1)); bad += np != 4 || ajuste(1, -1) != -1;
    B.usb_mt = 1;
    fbx_page_tag(&B, o, sizeof o, &pn, &np);
    printf("con las 8 pistas: GLO tiene %u páginas\n", np); bad += np != 5;
    int a = ajuste(1, -1), w = ajuste(1, 1), r = ajuste(1, -1);
    printf("AJUSTE 1: %d, escribo 1 -> %d, leo %d (usbmix %u)\n", a, w, r, B.usbmix); bad += a != 0 || w != 1 || r != 1 || B.usbmix != 1;
    for (unsigned i = 0; i < 3000 && !DEVN; i++) { B.now++; fg_box_tick(&B, B.now); fg_box_idle(&B); }
    printf("ajustes del aparato guardados: %u bytes, AUDIO USB = %u\n", DEVN, DEVN >= 10 ? DEV[9] : 99); bad += DEVN < 10 || DEV[9] != 1;
    /* la pista 1 por USB: más fuerte con SAT a tope (la saturación ya va en lo que sale) */
    fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0);
    double e0 = energia(0, 3000);
    B.MX.st[0].v[FGX_SAT] = 127;
    double e1 = energia(0, 3000);
    B.MX.st[0].v[FGX_SAT] = 0;
    double e2 = energia(0, 3000);
    printf("pista 1 por USB: SAT 0 %.3g, SAT 127 %.3g (x%.2f), SAT 0 otra vez %.3g (x%.2f)\n", e0, e1, e1 / (e0 + 1), e2, e2 / (e0 + 1));
    bad += !(e0 > 0) || e1 < e0 * 1.3 || e2 > e0 * 1.15 || e2 < e0 * 0.85;
    printf(bad ? "FALLAS %d\n" : "todo bien\n", bad);
    return bad;
}
