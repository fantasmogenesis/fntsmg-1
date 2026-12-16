/* 0.11: los 16 FX de performance (cada uno cambia el sonido, sostenido con FX y con TECLAS), TECLAS (en la página FX
 * las blancas son efectos sin sostenerlo; TOQUE prende y apaga; HOME, SELECT o SEQ las regresan), los PADS MIDI (y
 * APRENDER), el metrónomo y la CUENTA, HOME siempre primero al visual limpio, el cajón del paso que no se queda pegado y
 * los ajustes del aparato que se guardan */
#include <stdio.h>
#include <string.h>
#include <math.h>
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
static int bad;
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "bien " : "FALLA", what); bad += !c; }

#define NMAX (FG_SR * 4)
static int16_t OUT[NMAX * 2];
static unsigned nout;
static double acc;
static void run(unsigned ms)                                    /* toca ms y lo guarda en OUT (desde nout) */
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
static void fresh(int keep)
{
    if (!keep) memset(SLOTN, 0, sizeof SLOTN);
    B.store_write = s_write; B.store_read = s_read; B.store_has = s_has;
    fg_box_init(&B, VMEM, 240, 240, 4, 7); fg_box_boot(&B);
    nout = 0; acc = 0;
}
static void btn(unsigned id) { fg_box_button(&B, id, 1); fg_box_button(&B, id, 0); }
static void play(void) { btn(FB_PLAY); }
static void fxpage(void) { B.fxmode = 1; btn(FB_FX); }        /* TECLAS en EN LA PÁGINA FX y la página FX abierta */
static double energy(unsigned a, unsigned b) { double e = 0; for (unsigned i = a; i < b && i < nout; i++) e += (double)OUT[i] * OUT[i]; return e; }

int main(void)
{
    /* 1. cada FX, con TECLAS en la página FX y sostenido con FX, contra lo mismo sin él */
    static int16_t ref[NMAX * 2];
    unsigned nref;
    fresh(0); play(); run(500); nout = 0; run(2500); memcpy(ref, OUT, sizeof OUT); nref = nout;
    static const char *N[16] = {"REPITE 1/4", "REPITE 1/8", "REPITE 1/16 T", "REPITE 1/32", "STUTTER 16", "BITS", "GATE", "REVERB",
                                "ECO DUB", "BANDAS", "AZAR", "BARRIDO", "SIN BAJOS", "PHASER", "SCATTER", "FILL"};
    for (unsigned hold = 0; hold < 2u; hold++) for (unsigned f = 0; f < 16; f++) {
        fresh(0);
        if (!hold) { fxpage(); if (f == 0) ok(B.fxmode == 1 && B.fxlive && B.page == PG_FX, "TECLAS: la página FX abierta"); }
        play(); run(500); nout = 0;
        if (hold) fg_box_button(&B, FB_FX, 1);
        fg_box_key(&B, W2K[f], 1);
        int on = (B.perf >> f) & 1u;
        run(2500);
        fg_box_key(&B, W2K[f], 0);
        if (hold) fg_box_button(&B, FB_FX, 0);
        double ed = 0, er = 0;
        for (unsigned i = 0; i < nref && i < nout; i++) { double d = (double)OUT[i] - ref[i]; ed += d * d; er += (double)ref[i] * ref[i]; }
        double db = 10 * log10((ed + 1) / (er + 1));
        char w[96]; snprintf(w, sizeof w, "%-14s %s: prende y cambia el sonido (%.1f dB)", N[f], hold ? "con FX" : "TECLAS", db);
        ok(on && db > -20.0, w);
    }

    /* 2. ECO DUB: al soltarlo el eco sigue un compás; SCATTER: la cinta se queda quieta mientras suena */
    fresh(0); fxpage(); play(); run(300);
    fg_box_key(&B, W2K[8], 1); run(600); fg_box_key(&B, W2K[8], 0); run(5);
    ok(B.MX.dub_tail > 0 && !(B.MX.perf & FGP_DUB), "ECO DUB suelto: el eco sigue");
    fg_box_key(&B, W2K[14], 1); run(50);
    { uint32_t w0 = B.MX.capw; run(400); ok(B.MX.capw == w0, "SCATTER: revuelve lo que ya sonó (la cinta no graba)"); }
    fg_box_key(&B, W2K[14], 0); run(50);
    { uint32_t w0 = B.MX.capw; run(100); ok(B.MX.capw != w0, "al soltarlo vuelve a grabar"); }

    /* 3. TOQUE en PRENDE Y APAGA: un toque lo pone, otro lo quita; HOME, SELECT y SEQ regresan las blancas a pasos */
    fresh(0); B.fxtoque = 1; fxpage();
    fg_box_key(&B, W2K[5], 1); fg_box_key(&B, W2K[5], 0);
    ok((B.perf >> 5) & 1u, "PRENDE Y APAGA: BITS se queda al soltar");
    fg_box_key(&B, W2K[5], 1); fg_box_key(&B, W2K[5], 0);
    ok(!((B.perf >> 5) & 1u), "otro toque lo quita");
    btn(FB_HOME);
    { unsigned st0 = B.Q.pat[B.s.cur].tr[B.sel].st[3].v; fg_box_key(&B, W2K[3], 1); fg_box_key(&B, W2K[3], 0);
      ok(B.fxmode == 1 && B.Q.pat[B.s.cur].tr[B.sel].st[3].v != st0 && !B.perf, "HOME: la blanca vuelve a ser un paso (TECLAS sigue puesto)"); }
    btn(FB_FX); fg_box_enc(&B, FE_SELECT, 1); run(50);
    fg_box_key(&B, W2K[5], 1); fg_box_key(&B, W2K[5], 0);
    ok(!B.perf, "SELECT: también");
    btn(FB_FX); btn(FB_SEQ);
    fg_box_key(&B, W2K[5], 1); fg_box_key(&B, W2K[5], 0);
    ok(!B.perf, "SEQ: también");
    fresh(0); btn(FB_FX);
    fg_box_key(&B, W2K[5], 1); fg_box_key(&B, W2K[5], 0);
    ok(B.page == PG_FX && !B.perf, "con TECLAS en AL SOSTENER FX: en la página FX las blancas no son efectos");

    /* 3b. una blanca de paso que se suelta con FX abajo sale de los pasos sostenidos (el cajón no se queda) */
    fresh(0); fg_box_key(&B, W2K[2], 1); run(100);
    fg_box_button(&B, FB_FX, 1); run(50); fg_box_key(&B, W2K[2], 0); fg_box_button(&B, FB_FX, 0); run(50);
    ok(B.nhw == 0, "paso, FX, se suelta el paso: ningún paso queda sostenido");

    /* 3c. FX + SEQ: los efectos fijos en las blancas en cualquier página (sin abrir FX); SEQ los quita */
    fresh(0); fg_box_button(&B, FB_FX, 1); btn(FB_SEQ); fg_box_button(&B, FB_FX, 0); run(50);
    ok(B.fxfijo && B.page != PG_FX, "FX + SEQ: efectos fijos, sin abrir la página FX");
    btn(FB_EDIT); fg_box_key(&B, W2K[5], 1);
    ok((B.perf >> 5) & 1u, "fijos: en EDIT una blanca es un efecto");
    fg_box_key(&B, W2K[5], 0);
    btn(FB_HOME); fg_box_key(&B, W2K[6], 1);
    ok((B.perf >> 6) & 1u, "y en el visual también");
    fg_box_key(&B, W2K[6], 0);
    btn(FB_SEQ);
    { unsigned st0 = B.Q.pat[B.s.cur].tr[B.sel].st[3].v; fg_box_key(&B, W2K[3], 1); fg_box_key(&B, W2K[3], 0);
      ok(!B.fxfijo && !B.perf && B.Q.pat[B.s.cur].tr[B.sel].st[3].v != st0, "SEQ: las blancas regresan a pasos"); }

    /* 4. PADS MIDI: canal 10 desde la nota 36; APRENDER toma el primer pad */
    fresh(0); B.pad_ch = 10; B.pad_note = 36;
    fg_box_midi_in(&B, 0, 0x99, 36 + 5, 100);
    ok((B.perf >> 5) & 1u, "pad 6 (nota 41, canal 10): BITS");
    fg_box_midi_in(&B, 0, 0x89, 36 + 5, 0);
    ok(!((B.perf >> 5) & 1u), "al soltarlo se quita");
    fg_box_midi_in(&B, 0, 0x99, 36 + 20, 100);
    ok(!B.perf, "una nota fuera de los 16 pads no es efecto");
    B.pad_learn = 1;
    fg_box_midi_in(&B, 0, 0x92, 60, 90);
    ok(B.pad_ch == 3 && B.pad_note == 60 && !B.pad_learn && !B.perf, "APRENDER: canal 3, nota 60");
    fg_box_midi_in(&B, 0, 0x92, 60 + 12, 90);
    ok((B.perf >> 12) & 1u, "y el pad 13 es SIN BAJOS");

    /* 5. el metrónomo: lo que cambia contra lo mismo sin él son solo los clics, uno por tiempo */
    unsigned beat = (unsigned)((FG_SR * 60u + B.s.bpm / 2u) / B.s.bpm);
    fresh(0); play(); run(2100); memcpy(ref, OUT, sizeof OUT); nref = nout;
    fresh(0); B.metro = 2; B.mvol = 127; play(); run(2100);
    unsigned on[16], no = 0, last = 0;
    for (unsigned i = 0; i < nout / 2 && i < nref / 2 && no < 16; i++) {
        int v = OUT[2 * i] - ref[2 * i], big = v > 1500 || v < -1500;
        if (big && (!no || i - last > 2000u)) on[no++] = i;
        if (big) last = i;
    }
    int even = no >= 4;
    for (unsigned k = 1; k < no; k++) { int d = (int)(on[k] - on[k - 1]) - (int)beat; if (d < -3 || d > 3) even = 0; }
    { char w[96]; snprintf(w, sizeof w, "SIEMPRE: %u clics a un tiempo exacto (%u muestras)", no, beat); ok(even, w); }
    ok(no && on[0] < 64u + 8u, "el primero, en el arranque");
    if (no >= 2) {
        int a0 = 0, a1 = 0;
        for (unsigned i = on[0]; i < on[0] + 200u; i++) { int v = OUT[2 * i] - ref[2 * i]; if (v < 0) v = -v; if (v > a0) a0 = v; }
        for (unsigned i = on[1]; i < on[1] + 200u; i++) { int v = OUT[2 * i] - ref[2 * i]; if (v < 0) v = -v; if (v > a1) a1 = v; }
        ok(a0 > a1, "el 1 del compás, más fuerte");
    }
    fresh(0); B.metro = 1; B.mvol = 127; run(5);
    ok(B.a_metro == 0, "AL GRABAR: sin REC no suena");
    btn(FB_REC); run(5);
    ok(B.a_metro == 1, "con REC, sí");

    /* 6. la CUENTA: REC + PLAY parado = un compás de clics y luego arranca */
    fresh(0); B.cuenta = 1; B.mvol = 127; btn(FB_REC); run(5);
    play(); run(5);
    ok(!B.Q.playing && B.playing, "con CUENTA: el secuenciador espera");
    { unsigned ms = 5; while (!B.Q.playing && ms < 4000u) { run(1); ms++; }
      unsigned bar = 4u * 60000u / B.s.bpm;
      char w[96]; snprintf(w, sizeof w, "arranca después de un compás (%u ms, el compás son %u)", ms, bar);
      ok(ms + 3u >= bar && ms <= bar + 3u, w); }

    /* 7. HOME: primero el visual limpio, desde donde sea; ya ahí, los PATRONES */
    fresh(0);
    ok(B.seqmode && !B.at_home, "al encender: la secuencia");
    btn(FB_HOME); ok(B.at_home && B.page == PG_EDIT, "HOME: el visual");
    btn(FB_HOME); ok(B.page == PG_PATS, "otra vez: los PATRONES");
    btn(FB_HOME); ok(B.at_home && B.page == PG_EDIT, "otra vez: el visual");
    btn(FB_ENV); btn(FB_HOME); ok(B.at_home && B.page == PG_EDIT, "desde la mezcla: el visual");
    B.seqmode = 0; btn(FB_LFO); btn(FB_HOME); ok(B.at_home && B.page == PG_EDIT, "sin la secuencia, desde LFO: el visual (no los PATRONES)");
    fg_box_enc(&B, FE_K1, 1); run(50); btn(FB_HOME); ok(B.at_home && B.page == PG_EDIT && B.now >= B.ov.until, "con una perilla encima: el visual limpio");

    /* 8. los ajustes del aparato se guardan y se leen al encender */
    fresh(0);
    btn(FB_GLO); btn(FB_GLO); btn(FB_GLO); btn(FB_GLO);           /* GLO pág. 4 */
    ok(B.page == PG_GLO && B.pn == 3, "GLO pág. 4");
    fg_box_enc(&B, FE_K2, 10); run(300); fg_box_enc(&B, FE_K4, 10); run(300);   /* METRÓNOMO, CUENTA */
    ok(B.metro == 2 && B.cuenta == 1, "METRÓNOMO SIEMPRE y CUENTA con las perillas");
    for (int k = 0; k < 4; k++) btn(FB_FX);
    ok(B.page == PG_FX && B.pn == 3 && !B.fxmode, "FX pág. 4 (cuatro toques rápidos: las páginas, sin TECLAS)");
    fg_box_enc(&B, FE_K2, 10); run(300); fg_box_enc(&B, FE_K3, 40); run(300); fg_box_enc(&B, FE_K1, 10); run(300);
    ok(B.fxtoque == 1 && B.pad_ch > 0 && B.fxmode == 1, "TOQUE, PADS MIDI y TECLAS con las perillas");
    unsigned ch = B.pad_ch;
    run(1500);
    fresh(1);
    ok(B.fxtoque == 1 && B.pad_ch == ch && B.metro == 2 && B.cuenta == 1 && B.mvol == 90 && B.pad_note == 36 && B.fxmode == 1 && !B.fxlive,
       "al encender: TOQUE, PADS MIDI, METRÓNOMO, CUENTA y TECLAS guardados (la página FX cerrada)");
    printf(bad ? "\n%d FALLAS\n" : "\ntodo bien\n", bad);
    return bad ? 1 : 0;
}
