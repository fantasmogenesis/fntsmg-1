/* Los FX de performance, 14-dic: con FX sostenido las negras 1–8 eligen las pistas que los reciben (las demás pasan
 * tal cual, muestra por muestra), lo que se gira con el efecto apretado regresa al soltarlo (y puesto se queda), el
 * catálogo en FX pág. 5 LUGARES (se guarda en el proyecto; la v12 abre con los de siempre) y que caen en la rejilla del
 * secuenciador: REPITE desde el tiempo, la cinta y el BARRIDO amarrados a la fase del secuenciador */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "fg_box.h"
static fg_box_t B;
static uint8_t VMEM[100000];
static uint8_t SLOT[FBX_DEV_SLOT + 1][16384];
static uint32_t SLOTN[FBX_DEV_SLOT + 1];
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
uint32_t fg_now(void) { return 0; }
static int s_write(unsigned slot, const void *d, uint32_t n) { if (n > sizeof SLOT[0]) return -1; memcpy(SLOT[slot], d, n); SLOTN[slot] = n; return 0; }
static int s_read(unsigned slot, void *d, uint32_t cap, uint32_t *n) { if (!SLOTN[slot] || SLOTN[slot] > cap) return -1; memcpy(d, SLOT[slot], SLOTN[slot]); *n = SLOTN[slot]; return 0; }
static int s_has(unsigned slot) { return SLOTN[slot] != 0; }
static const uint8_t W2K[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t B2K[8] = {1, 3, 5, 8, 10, 13, 15, 17};
static int bad;
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "bien " : "FALLA", what); bad += !c; }

#define NMAX (FG_SR * 3)
static int16_t OUT[NMAX * 2];
static unsigned nout;
static double acc;
static void run(unsigned ms)
{
    static int32_t o[2 * FG_BLOCK];
    for (unsigned i = 0; i < ms; i++) {
        B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0;
        while (acc >= FG_BLOCK) {
            acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK);
            for (unsigned k = 0; k < 2 * FG_BLOCK && nout < NMAX * 2; k++) OUT[nout++] = (int16_t)o[k];
        }
        fg_box_idle(&B);
    }
}
static void fresh(void)
{
    memset(SLOTN, 0, sizeof SLOTN);
    B.store_write = s_write; B.store_read = s_read; B.store_has = s_has;
    fg_box_init(&B, VMEM, 240, 240, 4, 7); fg_box_boot(&B);
    nout = 0; acc = 0;
}
static void btn(unsigned id) { fg_box_button(&B, id, 1); fg_box_button(&B, id, 0); }
static void black(unsigned t) { fg_box_key(&B, B2K[t], 1); fg_box_key(&B, B2K[t], 0); }
/* solo el bombo suena; el FX f (blanca) prendido con FX sostenido mientras se toca, con las pistas que elija `tr` */
static void take(int f, unsigned tr, int16_t *dst, unsigned *n)
{
    fresh();
    fg_box_button(&B, FB_FX, 1);
    for (unsigned t = 0; t < 8; t++) if (!((tr >> t) & 1u)) black(t);
    fg_box_button(&B, FB_FX, 0);
    fg_box_key(&B, 20, 1); for (unsigned t = 1; t < 8; t++) black(t); fg_box_key(&B, 20, 0);   /* MUTE + negras: solo el bombo */
    btn(FB_PLAY); run(400); nout = 0;
    if (f >= 0) { fg_box_button(&B, FB_FX, 1); fg_box_key(&B, W2K[f], 1); }
    run(1500);
    memcpy(dst, OUT, nout * sizeof OUT[0]); *n = nout;
}
static int same(const int16_t *a, unsigned na, const int16_t *b, unsigned nb)
{
    if (na != nb || !na) return 0;
    return memcmp(a, b, na * sizeof a[0]) == 0;
}
static int quiet(const int16_t *a, unsigned n) { for (unsigned i = 0; i < n; i++) if (a[i]) return 0; return 1; }

int main(void)
{
    /* 1. FX + negras: eligen las pistas; ninguna = todas; soltar FX no abre la página */
    fresh();
    ok(B.fxtr == 0xFF && B.MX.fxtr == 0xFF && B.Q.pmask == 0xFF, "de entrada todas las pistas reciben los FX");
    fg_box_button(&B, FB_FX, 1); black(0); black(1); fg_box_button(&B, FB_FX, 0); run(20);
    ok(B.fxtr == 0xFC && B.MX.fxtr == 0xFC && B.Q.pmask == 0xFC, "FX + negras 1 y 2: las quita (mezcla y secuenciador)");
    ok(B.page != PG_FX, "FX usado con las negras: al soltarlo no abre la página");
    ok(strstr(B.msg, "PISTAS") && strstr(B.msg, " 3") && !strstr(B.msg, " 1 "), "el aviso dice qué pistas");
    fg_box_button(&B, FB_FX, 1); for (unsigned t = 2; t < 8; t++) black(t); fg_box_button(&B, FB_FX, 0); run(20);
    ok(B.fxtr == 0xFF, "sin ninguna: vuelven todas");
    fg_box_button(&B, FB_FX, 1); black(3); fg_box_button(&B, FB_FX, 0); black(3); run(20);
    ok(B.fxtr == 0xF7, "la negra sin FX elige la pista, como siempre (no cambia las de los FX)");

    /* 2. el bombo fuera de los FX suena tal cual; dentro, cambia. Para cada FX de la mezcla y para REPITE */
    static int16_t ref[NMAX * 2], a[NMAX * 2];
    unsigned nref, na;
    take(-1, 0xFF, ref, &nref);
    ok(!quiet(ref, nref), "el bombo solo suena");
    static const int FX[] = {5, 6, 7, 8, 9, 11, 12, 13, 2, 3, 4, 14, 0, 1, 10};
    static const char *N[] = {"BITS", "GATE", "REVERB", "ECO DUB", "BANDAS", "BARRIDO", "SIN BAJOS", "PHASER", "REPITE 1/16 T",
                              "REPITE 1/32", "STUTTER 16", "SCATTER", "REPITE 1/4", "REPITE 1/8", "AZAR"};
    for (unsigned k = 0; k < sizeof FX / sizeof FX[0]; k++) {
        char w[96];
        take(FX[k], 0xFE, a, &na);
        snprintf(w, sizeof w, "%-14s sin el bombo: el bombo sale igual, muestra por muestra", N[k]);
        ok(same(a, na, ref, nref), w);
        if (!same(a, na, ref, nref)) { unsigned i = 0; while (i < na && a[i] == ref[i]) i++; printf("   n %u/%u, primera diferencia %u: %d vs %d\n", na, nref, i, a[i], ref[i]); }
        if (FX[k] == 10) continue;                       /* (AZAR con un solo golpe por compás puede caer igual) */
        take(FX[k], 0xFF, a, &na);
        snprintf(w, sizeof w, "%-14s con el bombo: cambia", N[k]);
        ok(!same(a, na, ref, nref), w);
    }

    /* 3. lo que se gira con el efecto apretado regresa al soltarlo; puesto, se queda */
    fresh(); btn(FB_PLAY); run(200);
    fg_box_button(&B, FB_FX, 1); fg_box_key(&B, W2K[8], 1); run(20);   /* ECO DUB */
    fg_box_enc(&B, FE_K1, 5); run(20);
    ok(B.pk[8][0] == 69 && B.MX.pk[2][0] == 69, "K1 con ECO DUB apretado: +5 llega al eco");
    ok(strstr(B.ov.label, "REGRESA") && B.ov.ghost >= 0 && B.ov.ghost < B.ov.bar, "el aviso dice REGRESA y marca adónde");
    fg_box_key(&B, W2K[8], 0); run(20);
    ok(B.pk[8][0] == 64 && B.MX.pk[2][0] == 64, "al soltar la blanca: K1 regresa a 64 (y el eco también)");
    fg_box_key(&B, W2K[8], 1); fg_box_button(&B, FB_FX, 0); run(20);   /* soltar FX antes: se queda puesto */
    run(1000); fg_box_enc(&B, FE_K1, 5); run(20);
    unsigned kv = B.pk[8][0];
    ok(B.ov.ghost < 0 && !strstr(B.ov.label, "REGRESA"), "puesto: sin marca, no dice REGRESA");
    fg_box_key(&B, W2K[8], 0); run(20);
    ok((B.latch >> 8) & 1u && kv != 64 && B.pk[8][0] == kv && B.MX.pk[2][0] == kv, "puesto: lo girado se queda");

    /* 4. FX pág. 5 LUGARES: una blanca, K1 el efecto, K4 los de fábrica; se guarda en el proyecto */
    fresh();
    btn(FB_FX); for (unsigned k = 0; k < 6 && !(B.page == PG_FX && B.pn == 4); k++) btn(FB_FX);
    ok(B.page == PG_FX && B.pn == 4, "FX pág. 5: LUGARES");
    fg_box_key(&B, W2K[2], 1); fg_box_key(&B, W2K[2], 0); run(20);
    ok(B.lug == 2 && (B.perf & 4u) == 0, "la blanca elige el lugar (no prende el efecto)");
    for (unsigned k = 0; k < 80 && B.s.fxsel[2] != 17; k++) { fg_box_enc(&B, FE_K1, 1); run(5); }
    ok(B.s.fxsel[2] == 17 && fbx_fx_of(&B, 2) == 17, "K1: la blanca 3 ahora es SIN AGUDOS");
    ok(B.pdirty, "el proyecto cambió");
    btn(FB_HOME); run(20);
    fg_box_button(&B, FB_FX, 1); fg_box_key(&B, W2K[2], 1); run(50);
    ok((B.MX.perf & FGP_HICUT) && !(B.MX.perf & FGP_STUT16T), "FX + blanca 3: suena SIN AGUDOS, no REPITE 1/16 T");
    ok(strstr(B.msg, "SIN AGUDOS") != 0, "el aviso dice SIN AGUDOS");
    fg_box_key(&B, W2K[2], 0); fg_box_button(&B, FB_FX, 0); run(20);
    static uint8_t pk[200000], pk12[200000];
    uint32_t n = fg_box_pack(&B, pk, sizeof pk);
    fresh();
    ok(n && fg_box_unpack(&B, pk, n) == 0 && B.s.fxsel[2] == 17 && B.s.fxsel[3] == 3, "al guardar y abrir: se queda");
    {   /* la v12: sin los 16 bytes (van después de TOCAR) */
        uint32_t at = 8u + offsetof(fbx_song_t, hand) + (offsetof(fbx_song_t, eng) - offsetof(fbx_song_t, edited)) + 1u + 1u +
                      sizeof B.s.env + sizeof B.s.gate + sizeof B.s.toca;
        ok(pk[8u + offsetof(fbx_song_t, hand) + (offsetof(fbx_song_t, eng) - offsetof(fbx_song_t, edited))] == 0, "(sin motores cambiados)");
        memcpy(pk12, pk, at); memcpy(pk12 + at, pk + at + 16u, n - at - 16u);
        uint32_t h[2]; memcpy(h, pk12, 8); h[1] = 12u | (h[1] & 0xFF00u) | (uint32_t)FBX_SONG_V12 << 16; memcpy(pk12, h, 8);
        fresh();
        ok(fg_box_unpack(&B, pk12, n - 16u) == 0 && B.s.fxsel[2] == 2 && B.s.fxsel[15] == 15, "un proyecto de la v12 abre con los 16 de siempre");
    }
    fg_box_unpack(&B, pk, n);
    btn(FB_FX); for (unsigned k = 0; k < 6 && !(B.page == PG_FX && B.pn == 4); k++) btn(FB_FX);
    fg_box_enc(&B, FE_K4, 4); run(20);
    ok(B.s.fxsel[2] == 2, "K4 DE FÁBRICA: los 16 de siempre");

    /* 5. en la rejilla: REPITE desde el tiempo, la cinta desde la siguiente línea, el BARRIDO con la fase */
    {
        int okr = 1, oks = 1, okb = 1;
        for (unsigned d = 0; d < 6; d++) {
            fresh(); btn(FB_PLAY); run(300 + d * 37);
            fg_box_button(&B, FB_FX, 1); fg_box_key(&B, W2K[0], 1); run(3);
            for (unsigned t = 0; t < 8; t++) if (B.Q.repK[t] >= 0 && (B.Q.repA[t] % 4) != 0) okr = 0;
            fg_box_key(&B, W2K[0], 0);
            run(20); uint32_t bph = B.MX.bph, w = B.MX.capw;
            fg_box_key(&B, W2K[4], 1); run(4);                     /* STUTTER 16: el pedazo acaba en la línea de 1/16 */
            uint32_t end = B.MX.anchor + 4u, ph = bph + (end - w) * B.MX.binc, f = ph * 32u;   /* (32 dieciseisavos en 8 tiempos) */
            if (!B.MX.bsync || (f > 0x08000000u && f < 0xF8000000u) || end - w > B.MX.loop_len + 2u * FG_BLOCK) { oks = 0; printf("   stut: sync %u f %08x end-w %d loop %u\n", B.MX.bsync, f, (int)(end - w), B.MX.loop_len); }
            fg_box_key(&B, W2K[4], 0); fg_box_key(&B, W2K[11], 1); run(4);
            uint32_t bp = B.MX.bph, sw = B.MX.swph;                  /* BARRIDO (K1 64: 4 tiempos): su fase es la del compás ×2 */
            int32_t dlt = (int32_t)(sw - bp * 2u);
            if (dlt < -(int32_t)(B.MX.binc * 2u * FG_BLOCK * 2u) || dlt > (int32_t)(B.MX.binc * 2u * FG_BLOCK * 2u)) { okb = 0; printf("   barr: bp %08x sw %08x dlt %d binc %u\n", bp, sw, dlt, B.MX.binc); }
            fg_box_key(&B, W2K[11], 0); fg_box_button(&B, FB_FX, 0);
        }
        ok(okr, "REPITE 1/4: repite el tiempo que suena (desde su primer paso)");
        ok(oks, "STUTTER 16: el pedazo cae en la línea de 1/16 del secuenciador");
        ok(okb, "BARRIDO: su vaivén va con el compás");
    }

    printf(bad ? "\n%d MAL\n" : "\ntodo bien\n", bad);
    return bad != 0;
}
