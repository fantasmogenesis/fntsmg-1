/* 0.11 rc2: lo que vio la revisión de la guía. REPETICIONES entero; un efecto fijo solo toma las perillas 1 y 2 en
 * FX págs. 1 y 2; MEZCLA INICIAL respeta la pista que manda el SIDECHAIN; un sonido guardado sirve en cualquier pista
 * con el mismo motor */
#include <stdio.h>
#include <string.h>
#include "fg_box.h"
static fg_box_t B;
static uint8_t VMEM[100000], buf[16384];
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
uint32_t fg_now(void) { return 0; }
static const uint8_t W2K[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static int bad;
static double et[8];
static unsigned non[8], nnote[8][128];
static void run(unsigned ms)
{
    static int32_t o[2 * FG_BLOCK];
    static double acc;
    for (unsigned i = 0; i < ms; i++) {
        B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0;
        while (acc >= FG_BLOCK) {
            acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK);
            for (unsigned t = 0; t < 8; t++) for (unsigned k = 0; k < FG_BLOCK; k++) et[t] += (double)B.trk[t][k] * B.trk[t][k];
            uint32_t p;
            while (fg_box_midi_out(&B, &p)) if (((p >> 8) & 0xF0u) == 0x90u) { unsigned c = (p >> 8) & 15u, t = (c - B.och) & 15u; if (t < 8) { non[t]++; nnote[t][(p >> 16) & 127u]++; } }
        }
        fg_box_idle(&B);
    }
}
static void zero(void) { memset(et, 0, sizeof et); memset(non, 0, sizeof non); memset(nnote, 0, sizeof nnote); }
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "bien " : "FALLA", what); bad += !c; }
static void btn(unsigned id) { fg_box_button(&B, id, 1); fg_box_button(&B, id, 0); run(30); }
static void sel(unsigned t) { while (B.sel != t) { fg_box_enc(&B, FE_SELECT, 1); run(10); } }
static const char *name(unsigned t) { return fbx_model_name(&B, t, B.s.model[t]) + 1; }
static int pick(unsigned t, const char *nm)           /* ALGO hasta ese motor */
{
    sel(t);
    for (int i = 0; i < 40; i++) { if (!strcmp(name(t), nm)) return 1; fg_box_enc(&B, FE_ALGO, 1); run(20); }
    return 0;
}
static int knob(unsigned k, int d, const char *want) { for (int i = 0; i < 80; i++) { fg_box_enc(&B, k, d); run(100); if (!strcmp(B.ov.value, want)) return 1; } return 0; }
static void page(unsigned btnid, unsigned pn) { B.page = 0; btn(btnid); while (B.pn != pn) btn(btnid); }

static int names_are(const char *a, const char *b2) { return !strcmp(B.names[0], a) && !strcmp(B.names[1], b2); }
int main(void)
{
    fg_box_init(&B, VMEM, 240, 240, 4, 1); fg_box_boot(&B); run(3000);
    if (B.seqmode) btn(FB_SEQ);

    /* 1. FX pág. 1: la perilla 2 se llama REPETICIONES, completa */
    page(FB_FX, 0);
    ok(!strcmp(B.names[1], "REPETICIONES"), "FX pág. 1: la perilla 2 dice REPETICIONES");

    /* 2. un efecto fijo (PHASER) toma las perillas 1 y 2 solo en FX págs. 1 y 2 */
    B.perf |= 1u << 13; B.perf_last = 13; B.perf_held = 0;
    page(FB_FX, 0);
    ok(names_are("PHASER RITMO", "PROFUNDIDAD"), "PHASER fijo en FX pág. 1: sus perillas, con el nombre entero");
    page(FB_FX, 2);
    ok(names_are("GATE", "RITMO"), "PHASER fijo en FX pág. 3: GATE y RITMO siguen siendo del gate");
    page(FB_FX, 3);
    ok(names_are("TECLAS", "TOQUE"), "en FX pág. 4: TECLAS y TOQUE");
    page(FB_FX, 4);
    ok(names_are("EFECTO", "LUGAR"), "en FX pág. 5: EFECTO y LUGAR");
    B.perf = 0;

    /* 3. ENV sostenido (MEZCLA INICIAL): la pista que manda el SIDECHAIN no se agacha sola, aunque no sea la 1 */
    B.s.duck_src = 4;
    sel(4); page(FB_ENV, 0); B.page = 0; run(50);
    fg_box_button(&B, FB_ENV, 1); run(1200); fg_box_button(&B, FB_ENV, 0); run(50);
    ok(B.s.mix2[4][3] == 0, "MEZCLA INICIAL en la pista 5, que manda: SIDECHAIN en cero");
    sel(0); B.page = 0; run(50);
    fg_box_button(&B, FB_ENV, 1); run(1200); fg_box_button(&B, FB_ENV, 0); run(50);
    ok(B.s.mix2[0][3] == 64, "MEZCLA INICIAL en la pista 1, que ya no manda: se agacha como las demás");
    B.s.duck_src = 0;

    /* 4. un sonido guardado con ÁCIDO en la pista 5 aparece en ÁCIDO de la pista 6 */
    sel(4);
    ok(!strcmp(name(4), "ÁCIDO"), "la pista 5 trae ÁCIDO");
    fg_box_button(&B, FB_HOME, 1); fg_box_button(&B, FB_SAVE, 1); fg_box_button(&B, FB_SAVE, 0); fg_box_button(&B, FB_HOME, 0); run(50);
    ok(pick(5, "ÁCIDO"), "ÁCIDO en la pista 6");
    int hay = 0;
    for (int i = 0; i < 40 && !hay; i++) { fg_box_enc(&B, FE_PRESET, 1); run(60); hay = strstr(B.ov.value, "ÁCIDO 1") != 0; }
    ok(hay, "PRESET en la pista 6 llega a ÁCIDO 1, guardado en la pista 5");

    printf(bad ? "FALLAS %d\n" : "todo bien\n", bad);
    return bad;
}
