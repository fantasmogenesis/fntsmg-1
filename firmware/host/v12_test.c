/* 0.11 d: todas las pistas siguen la NOTA BASE y la ESCALA de GLO, y la envolvente de EDIT pág. 3 (ATAQUE, CAÍDA,
 * SOSTÉN, SALIDA) es una ADSR normal en todos los motores de notas: se mide la envolvente real de cada uno con una nota
 * sostenida y soltada (¿sube con el ATAQUE?, ¿llega al SOSTÉN?, ¿respeta la SALIDA?) */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "fg_box.h"
static fg_box_t B;
static uint8_t VMEM[100000];
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
uint32_t fg_now(void) { return 0; }
static const uint8_t W2K[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static int bad, verbose;
#define NW 800                                           /* ventanas de 4 bloques (512 muestras, 11.6 ms) */
#define W(ms) ((unsigned)((ms) * (double)FG_SR / 512000.0))
static double win[NW];
static unsigned nwin, ncap;
static unsigned notes[64], nn, NT = 99;              /* NT: solo las notas MIDI de esa pista (99: todas) */
static unsigned TT = 4;                                  /* la pista que se mide */
static void run(unsigned ms)
{
    static int32_t o[2 * FG_BLOCK];
    static double acc, e, sm;
    static unsigned fill;
    for (unsigned i = 0; i < ms; i++) {
        B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0;
        while (acc >= FG_BLOCK) {
            acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK);
            for (unsigned k = 0; k < FG_BLOCK; k++) { e += (double)B.trk[TT][k] * B.trk[TT][k]; sm += B.trk[TT][k]; }
            if ((fill += FG_BLOCK) >= 512u) { if (ncap && nwin < NW) { double v = e / fill - (sm / fill) * (sm / fill); win[nwin++] = sqrt(v > 0 ? v : 0); } fill = 0; e = 0; sm = 0; }   /* (sin DC) */
            uint32_t p;
            while (fg_box_midi_out(&B, &p)) if (((p >> 8) & 0xF0u) == 0x90u && nn < 64 && (NT == 99 || ((((p >> 8) & 15u) - B.och) & 15u) == NT)) notes[nn++] = (p >> 16) & 127u;
        }
        fg_box_idle(&B);
    }
}
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "bien " : "FALLA", what); bad += !c; }
static void btn(unsigned id) { fg_box_button(&B, id, 1); fg_box_button(&B, id, 0); run(30); }
static void sel(unsigned t) { while (B.sel != t) { fg_box_enc(&B, FE_SELECT, 1); run(10); } }
static const char *name(unsigned t) { return fbx_model_name(&B, t, B.s.model[t]) + 1; }
static void env(unsigned t, unsigned a, unsigned d, unsigned s, unsigned r)
{
    uint8_t p[4] = {(uint8_t)a, (uint8_t)d, (uint8_t)s, (uint8_t)r};
    memcpy(B.s.env[t], p, 4); memcpy(B.envp[t], p, 4);
    fg_adsr_set(&B.envk[t], p, !(B.Q.kind[t] & FG_SEQ_REL), FG_SR);
}
static double ref[NW];
static double db(double x, double ref) { return 20.0 * log10((x + 1e-9) / (ref + 1e-9)); }
static double avg(unsigned a, unsigned b) { double s = 0; unsigned n = 0; for (unsigned i = a; i < b && i < nwin; i++) { s += win[i]; n++; } return n ? s / n : 0; }
/* la toma contra la referencia, en dB, ventana por ventana */
static double rel(unsigned a, unsigned b) { double s = 0, r = 0; for (unsigned i = a; i < b && i < nwin; i++) { s += win[i] * win[i]; r += ref[i] * ref[i]; } return 10.0 * log10((s + 1e-18) / (r + 1e-18)); }   /* (energía del tramo: el lazo, el ruido y el azar de cada motor no se alinean ventana por ventana) */
static int alive(void)
{
    const fbx_eng_t *e = &B.E[TT];
    if (e->k == FBX_EK_SYNTH) { for (int k = 0; k < FGY_VOICES; k++) if (e->u.synth.v[k].on) return 1; return 0; }
    return e->k == FBX_EK_CAND && e->u.cand.on;
}
static double peak(unsigned a, unsigned b) { double m = 0; for (unsigned i = a; i < b && i < nwin; i++) if (win[i] > m) m = win[i]; return m; }
/* una nota sostenida hold ms y luego tail ms de cola */
static unsigned reps = 1;                                /* los motores con ruido o azar propio: el promedio de varias notas */
static void take1(unsigned hold, unsigned tail);
static void take(unsigned hold, unsigned tail)
{
    static double acc2[NW];
    memset(acc2, 0, sizeof acc2);
    unsigned nw = 0;
    for (unsigned r = 0; r < reps; r++) { take1(hold, tail); for (unsigned i = 0; i < nwin; i++) acc2[i] += win[i] * win[i]; nw = nwin; }
    for (unsigned i = 0; i < nw; i++) win[i] = sqrt(acc2[i] / reps);
    nwin = nw;
}
static void take1(unsigned hold, unsigned tail)
{
    fbx_eng_t *e = &B.E[TT];                             /* (la cola larga de la toma anterior no se suma a esta) */
    if (e->k == FBX_EK_SYNTH) for (int k = 0; k < FGY_VOICES; k++) e->u.synth.v[k].on = 0;
    if (e->k == FBX_EK_CAND) e->u.cand.on = 0;
    B.envs[TT].lv = 0; B.envs[TT].st = FGA_REL;          /* (y su envolvente de pista, que el ataque retoma desde donde quedó) */
    run(400); nwin = 0; ncap = 1;
    fg_box_key(&B, W2K[0], 1); run(hold);
    fg_box_key(&B, W2K[0], 0); run(tail);
    ncap = 0;
}
static void nota(unsigned t, unsigned v) { unsigned m = B.s.model[t]; B.s.p[t][m][0] = (uint8_t)v; B.Q.pbase[t][m][0] = (uint8_t)v; }
static void glo(unsigned transp_scale_idx, int v)       /* GLO pág. 1: K3 NOTA BASE, K4 ESCALA */
{
    if (transp_scale_idx == 2) B.s.transp = (int8_t)v; else B.s.scale = (uint8_t)v;
    B.Q.transp = B.s.transp; B.Q.scale = B.s.scale;
}

int main(int argc, char **argv)
{
    verbose = argc > 1 ? (argc > 2 ? 2 : 1) : 0;
    fg_box_init(&B, VMEM, 240, 240, 4, 1); fg_box_boot(&B); run(3000);
    if (B.seqmode) btn(FB_SEQ);
    B.mnotes_out = 1;

    /* ---- 1. ESCALA ---- */
    printf("-- escala y nota base\n");
    sel(4); btn(FB_ARP);                                 /* (las blancas son notas) */
    glo(2, 0); glo(3, 1);                                /* C MENOR */
    {   /* las 16 teclas de SINTE A en C menor, con su NOTA en otra parte (E) */
        int fine = 1;
        NT = 4; nota(4, 35);                                     /* 35·61/128 = 16: E2 */
        run(50);
        nn = 0;
        for (unsigned k = 0; k < 8; k++) { fg_box_key(&B, W2K[k], 1); run(40); fg_box_key(&B, W2K[k], 0); run(40); }
        static const uint8_t CM[7] = {0, 2, 3, 5, 7, 8, 10};
        if (verbose) { for (unsigned i = 0; i < nn; i++) printf(" %u", notes[i]); printf("\n"); }
        for (unsigned i = 0; i < nn; i++) { int in = 0; for (unsigned j = 0; j < 7; j++) in |= notes[i] % 12u == CM[j]; fine &= in; }
        ok(nn == 8 && fine, "SINTE A con su NOTA en E: las 8 teclas suenan en C menor");
        ok(nn >= 1 && notes[0] % 12u == 0, "la primera tecla es la tónica (C)");
        glo(2, 2);
        nn = 0; fg_box_key(&B, W2K[0], 1); run(40); fg_box_key(&B, W2K[0], 0); run(40);
        ok(nn == 1 && notes[0] % 12u == 2, "NOTA BASE +2: la primera tecla es D");
        glo(2, 0);
    }
    {   /* un paso grabado fuera de la escala se acomoda; CROMÁTICA lo deja */
        fg_track_t *tr = &B.Q.pat[B.Q.cur].tr[5];
        for (unsigned s = 0; s < 32; s++) tr->st[s].v = 0;
        tr->st[0].v = 1; for (unsigned i = 0; i < 12; i++) tr->st[0].lk[i] = 255; tr->st[0].lk[0] = 64 + 4;   /* E sobre C */
        NT = 5; nota(5, 0);                              /* NOTA = C1 */
        nn = 0; btn(FB_PLAY); run(300); btn(FB_PLAY); run(100);
        unsigned got = nn ? notes[0] : 0;
        ok(nn >= 1 && got % 12u != 4 && (got % 12u == 3 || got % 12u == 5), "SINTE B: un E grabado suena dentro de C menor");
        glo(3, 0);
        nn = 0; btn(FB_PLAY); run(300); btn(FB_PLAY); run(100);
        ok(nn >= 1 && notes[0] % 12u == 4, "CROMÁTICA: el E se queda E");
        glo(3, 1);
        tr->st[0].v = 0;
    }
    {   /* SAMPLE en el BOMBO (pista 1) sigue la NOTA BASE */
        unsigned t = 0;
        NT = 0; sel(t);
        for (int i = 0; i < 40 && strcmp(name(t), "SAMPLE"); i++) { fg_box_enc(&B, FE_ALGO, 1); run(20); }
        ok(!strcmp(name(t), "SAMPLE"), "ALGO llega a SAMPLE en el BOMBO");
        fg_track_t *tr = &B.Q.pat[B.Q.cur].tr[t];
        for (unsigned s = 0; s < 32; s++) tr->st[s].v = 0;
        tr->st[0].v = 1; for (unsigned i = 0; i < 12; i++) tr->st[0].lk[i] = 255;
        glo(2, 5);
        nn = 0; btn(FB_PLAY); run(300); btn(FB_PLAY); run(100);
        if (verbose) { printf(" sample:"); for (unsigned i = 0; i < nn; i++) printf(" %u", notes[i]); printf("\n"); }
        ok(nn >= 1 && notes[0] == 65, "SAMPLE en el BOMBO con NOTA BASE +5: suena 5 semitonos arriba (F)");
        glo(2, 0);
        tr->st[0].v = 0;
    }

    /* ---- 2. ADSR en todos los motores de notas ----
     * cada medida contra una toma de referencia del mismo motor con la ADSR sin CAÍDA ni ATAQUE: así lo que el motor
     * hace con su filtro o su timbre no cuenta, solo lo que hace la envolvente */
    printf("-- ADSR (CAÍDA 200 ms a SOSTÉN 64, SALIDA 300 ms; ATAQUE 300 ms; SALIDA 2 s; SALIDA 127 = la del motor)\n");
    NT = 99; TT = 4; sel(4);
    glo(3, 0);
    const char *seen[40]; unsigned ns = 0;
    for (int it = 0; it < 40; it++) {
        const char *nm = name(4);
        int rep = 0; for (unsigned i = 0; i < ns; i++) rep |= !strcmp(seen[i], nm);
        if (rep) break;
        seen[ns++] = nm;
        if (B.Q.kind[4] & FG_SEQ_REL) {
            char m[200];
            fbx_eng_t *E = &B.E[4];
            if (E->k == FBX_EK_SYNTH && E->u.synth.model == FGY_DUB) fg_synth_param(&E->u.synth, FGY_DUB, 4, 0);       /* (sin su eco) */
            if (E->k == FBX_EK_SYNTH && E->u.synth.model == FGY_SAMPLE) fg_synth_param(&E->u.synth, FGY_SAMPLE, 6, 64);  /* LAZO: sostiene */
            /* (sin lo que cambia solo de una nota a otra: el LFO libre de TABLA, la DERIVA de ENJAMBRE,
             * la SIMPATÍA y el MOVIMIENTO del RESONADOR) */
            static const struct { uint8_t cand, model, i; } QUIET[] = {{1, FGC_TABLA, 3}, {1, FGC_ENJAMBRE, 3}, {0, FGY_RESONADOR, 5}, {0, FGY_RESONADOR, 6}};
            for (unsigned q = 0; q < sizeof QUIET / sizeof QUIET[0]; q++) {
                if (QUIET[q].cand && E->k == FBX_EK_CAND && E->u.cand.model == QUIET[q].model) fg_cand_param_m(&E->u.cand, QUIET[q].model, QUIET[q].i, 0);
                if (!QUIET[q].cand && E->k == FBX_EK_SYNTH && E->u.synth.model == QUIET[q].model) fg_synth_param(&E->u.synth, QUIET[q].model, QUIET[q].i, 0);
            }
            /* referencia: arriba todo el rato y SALIDA de 8 s; cada toma se compara ventana por ventana contra ella */
            reps = 1;
            env(4, 0, 127, 127, 126); take(1500, 1200); memcpy(ref, win, sizeof ref);
            take(1500, 1200);
            double jit = fabs(rel(W(1000), W(1450))), jit0 = fabs(rel(0, 2));   /* cuánto cambia el motor de una nota a otra (azar, ruido, LFO libre) */
            if (verbose) printf("   %s: de una nota a otra %.1f dB al principio, %.1f dB sostenida\n", nm, jit0, jit);
            if (jit > 0.5 || jit0 > 3.0) {                   /* ruido o azar propio: 8 notas por medida */
                reps = 8;
                env(4, 0, 127, 127, 126); take(1500, 1200); memcpy(ref, win, sizeof ref);
                take(1500, 1200); jit = fabs(rel(W(1000), W(1450))); jit0 = fabs(rel(0, 2));
                if (verbose) printf("   %s, 8 notas: %.1f dB al principio, %.1f dB sostenida\n", nm, jit0, jit);
            }
            /* a. CAÍDA 200 ms a SOSTÉN 64 (−6 dB) */
            env(4, 0, 74, 64, 126); take(1500, 1200);
            double ds = rel(W(1000), W(1450)), d1 = rel(0, 2);
            if (verbose > 1) { printf("%s ref:", nm); for (unsigned i = 0; i < W(1600); i += 8) printf("%4.0f", db(ref[i], ref[W(500)])); printf("\n   S64:"); for (unsigned i = 0; i < W(1600); i += 8) printf("%4.0f", db(win[i], ref[i])); printf("\n"); }
            snprintf(m, sizeof m, "%-10s CAÍDA y SOSTÉN 64: arriba al empezar (%.1f dB), luego %.1f dB (−6)", nm, d1, ds);
            ok(ds > -7.5 - jit && ds < -4.5 + jit && d1 > -7.0 - jit0, m);
            /* b. SALIDA 300 ms (la de referencia, 8 s, baja 3.7 dB en 500 ms) */
            env(4, 0, 127, 127, 80); take(1500, 1200);
            double pr = rel(W(1400), W(1500)), r50 = rel(W(1545), W(1560)) - pr, r400 = rel(W(1900), W(1950)) - pr;   /* (contra su nivel al soltar) */
            snprintf(m, sizeof m, "%-10s SALIDA 300 ms: a 50 ms %.1f dB (−9), a 400 ms %.1f dB; la nota se apaga: %s", nm, r50, r400, alive() ? "no" : "sí");
            if (verbose > 1) { printf("ref:"); for (unsigned i = W(1300); i < W(2000); i += 3) printf("%4.0f", db(ref[i], ref[W(1450)])); printf("\nR300:"); for (unsigned i = W(1300); i < W(2000); i += 3) printf("%4.0f", db(win[i], win[W(1450)])); printf("\n"); }
            ok(r50 > -13.0 - jit && r50 < -6.0 + jit && r400 < -45.0 && !alive(), m);
            /* c. ATAQUE 300 ms */
            env(4, 80, 127, 127, 126); take(1500, 1200);
            if (verbose > 1) { printf("ATQ %s:", nm); for (unsigned i = 0; i < 30; i++) printf("%4.0f", db(win[i], ref[i])); printf("\n ref:"); for (unsigned i = 0; i < 30; i++) printf("%4.0f", db(ref[i], ref[W(1000)])); printf("\n"); }
            double a20 = rel(W(46), W(81)), at = rel(W(1000), W(1450));   /* (lineal: a ~60 ms, −14 dB) */
            snprintf(m, sizeof m, "%-10s ATAQUE 300 ms: a 46–81 ms %.1f dB (−14), después %.1f dB", nm, a20, at);
            ok(a20 < -9.0 && a20 > -20.0 && at > -1.5 - jit && at < 1.5 + jit, m);
            /* d. SALIDA 2 s */
            env(4, 0, 127, 127, 106); take(1500, 1200);
            double r500 = rel(W(1980), W(2020)) - rel(W(1400), W(1500));
            snprintf(m, sizeof m, "%-10s SALIDA 2 s: a 500 ms %.1f dB (−11.6)", nm, r500);
            ok(r500 > -15.0 - jit && r500 < -8.5 + jit, m);
            /* e. SALIDA 127: la del motor, y se apaga sola */
            reps = 1;
            env(4, 0, 74, 64, 127); take(800, 6000);
            snprintf(m, sizeof m, "%-10s SALIDA 127 (la del motor): suena %.1f dB del sostén y al final la nota se apaga: %s", nm, db(avg(W(600), W(750)), avg(W(600), W(750)) > 0 ? ref[W(700)] : 1), alive() ? "no" : "sí");
            ok(avg(W(600), W(750)) > 0 && !alive(), m);
            if (verbose > 1) { printf("ref:"); for (unsigned i = 0; i < W(2700); i += 6) printf("%4.0f", db(ref[i], ref[W(1000)])); printf("\n"); }
            env(4, 0, 127, 127, 127);
            if (E->k == FBX_EK_SYNTH && E->u.synth.model == FGY_DUB) fg_synth_param(&E->u.synth, FGY_DUB, 4, B.Q.pbase[4][B.s.model[4]][4]);
            if (E->k == FBX_EK_SYNTH && E->u.synth.model == FGY_SAMPLE) fg_synth_param(&E->u.synth, FGY_SAMPLE, 6, B.Q.pbase[4][B.s.model[4]][6]);
            for (unsigned q = 0; q < sizeof QUIET / sizeof QUIET[0]; q++) {
                unsigned v = B.Q.pbase[4][B.s.model[4]][QUIET[q].i];
                if (QUIET[q].cand && E->k == FBX_EK_CAND && E->u.cand.model == QUIET[q].model) fg_cand_param_m(&E->u.cand, QUIET[q].model, QUIET[q].i, v);
                if (!QUIET[q].cand && E->k == FBX_EK_SYNTH && E->u.synth.model == QUIET[q].model) fg_synth_param(&E->u.synth, QUIET[q].model, QUIET[q].i, v);
            }
        }
        fg_box_enc(&B, FE_ALGO, 1); run(30);
    }
    {   /* apagar la ADSR con una nota sostenida: no se queda colgada */
        while (strcmp(name(4), "SH")) { fg_box_enc(&B, FE_ALGO, 1); run(30); }
        env(4, 0, 74, 64, 80);
        run(300); nwin = 0; ncap = 1;
        fg_box_key(&B, W2K[0], 1); run(500);
        env(4, 0, 127, 127, 127);
        fg_box_key(&B, W2K[0], 0); run(3000); ncap = 0;
        ok(!alive(), "SH: la ADSR se apaga con la nota abajo y la nota no se queda colgada");
    }

    printf(bad ? "FALLAS %d\n" : "todo bien\n", bad);
    return bad;
}
