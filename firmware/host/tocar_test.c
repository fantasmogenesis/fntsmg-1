/* 0.11 e: TOCAR de DUB (EDIT pág. 4). Se mide en el audio de la pista, con el aparato entero:
 *   el RASGUEO (cuánto tarda en entrar cada nota del acorde), el ARPEGIO a tempo (cada nota cae en su dieciseisavo),
 *   el PULSO, DE LA ESCALA en C menor, INVERSIÓN AUTO, MODO e INVERSIÓN por paso, y el proyecto v12 (y la v11 con su
 *   TIPO de 8 acordes, que abre con el mismo acorde). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "fg_box.h"
static fg_box_t B;
static uint8_t VMEM[100000];
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
uint32_t fg_now(void) { return 0; }
static const uint8_t W2K[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static int bad;
static unsigned TT = 6;                                  /* SINTE C con DUB */
#define NCAP (FG_SR * 5)
static float cap[NCAP];
static unsigned ncap, capon;
static void run(unsigned ms)
{
    static int32_t o[2 * FG_BLOCK];
    static double acc;
    for (unsigned i = 0; i < ms; i++) {
        B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0;
        while (acc >= FG_BLOCK) {
            acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK);
            if (capon) for (unsigned k = 0; k < FG_BLOCK && ncap < NCAP; k++) cap[ncap++] = (float)B.trk[TT][k];
        }
        fg_box_idle(&B);
    }
}
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "bien " : "FALLA", what); bad += !c; }
static void btn(unsigned id) { fg_box_button(&B, id, 1); fg_box_button(&B, id, 0); run(30); }
static void sel(unsigned t) { while (B.sel != t) { fg_box_enc(&B, FE_SELECT, 1); run(10); } }
static const char *name(unsigned t) { return fbx_model_name(&B, t, B.s.model[t]) + 1; }
static void page(unsigned pn) { for (int i = 0; i < 8 && !(B.page == PG_EDIT && B.pn == pn); i++) btn(FB_EDIT); }
static void knob(unsigned k, int d) { fg_box_enc(&B, FE_K1 + k, d); run(20); }
static void toca(unsigned k, int v)                     /* EDIT pág. 4: la perilla k hasta el valor v */
{
    page(3);
    for (int i = 0; i < 300 && B.s.toca[TT][k] != v; i++) { int d = v - B.s.toca[TT][k]; knob(k, d > 0 ? 1 : -1); if (abs(d) < 24) run(120); }
}
static void silence(void) { fg_synth_t *y = &B.E[TT].u.synth; for (int k = 0; k < FGY_VOICES; k++) y->v[k].on = 0; run(50); }
static fgy_voice_t *voice(void)                          /* la voz de DUB más nueva */
{
    fg_synth_t *y = &B.E[TT].u.synth; fgy_voice_t *v = 0;
    for (int k = 0; k < FGY_VOICES; k++) if (y->v[k].on && (!v || y->v[k].age > v->age)) v = &y->v[k];
    return v;
}
/* la potencia de la frecuencia f en cap[a .. a + n) (Goertzel con ventana de Hann) */
static double gz(double f, unsigned a, unsigned n)
{
    double w = 2.0 * M_PI * f / FG_SR, c = 2.0 * cos(w), s1 = 0, s2 = 0;
    for (unsigned i = 0; i < n && a + i < ncap; i++) {
        double x = cap[a + i] * (0.5 - 0.5 * cos(2.0 * M_PI * i / n)), s0 = x + c * s1 - s2;
        s2 = s1; s1 = s0;
    }
    return s1 * s1 + s2 * s2 - c * s1 * s2;
}
static double hz(int q8) { return 440.0 * pow(2.0, (q8 / 256.0 - 69.0) / 12.0); }
#define WN 2048u
#define HOP 32u
/* dónde entra la frecuencia f: la primera ventana que pasa la mitad de su máximo (muestra del centro) */
static unsigned onset(double f, unsigned upto)
{
    double mx = 0;
    for (unsigned a = 0; a + WN < upto; a += HOP) { double p = gz(f, a, WN); if (p > mx) mx = p; }
    for (unsigned a = 0; a + WN < upto; a += HOP) if (gz(f, a, WN) > 0.5 * mx) return a + WN / 2u;
    return 0;
}
static double ms(double smp) { return smp * 1000.0 / FG_SR; }

/* los golpes de una figura: donde la energía (en tramos de 16 muestras) brinca; y qué nota suena en cada uno */
static unsigned hits(unsigned *at, unsigned max)
{
    static double e[NCAP / 16];
    unsigned nf = ncap / 16u, n = 0; double mx = 0;
    for (unsigned f = 0; f < nf; f++) { e[f] = 0; for (unsigned i = 0; i < 16; i++) { double x = cap[f * 16 + i]; e[f] += x * x; } if (e[f] > mx) mx = e[f]; }
    for (unsigned f = 8; f < nf && n < max; f++)
        if (e[f] > 4 * e[f - 8] && e[f] > 0.02 * mx && (!n || f * 16u > at[n - 1] + FG_SR / 25u)) at[n++] = f * 16u;
    return n;
}
static int pitch(unsigned a, const double *f)
{
    int best = 0; double p[3];
    for (int k = 0; k < 3; k++) { p[k] = gz(f[k], a + 256, 2048); if (p[k] > p[best]) best = k; }
    return best;
}

/* el rasgueo de una tecla: cuándo entra cada nota del acorde (en el audio) */
static int strum(unsigned modo, unsigned vel, double *d01, double *d12, int *order)
{
    toca(0, (int)modo); toca(1, (int)vel);
    fg_synth_t *y = &B.E[TT].u.synth;
    unsigned c3 = y->p[FGY_DUB][3];
    y->p[FGY_DUB][3] = 127;                               /* (CAÍDA larga: las tres se oyen parejo) */
    silence();
    ncap = 0; capon = 1; run(100);                       /* (silencio antes: la ventana ve entrar la primera) */
    fg_box_key(&B, W2K[0], 1); run(5);
    fgy_voice_t *v = voice();
    run(500); fg_box_key(&B, W2K[0], 0); run(50); capon = 0;
    y->p[FGY_DUB][3] = (uint8_t)c3;
    if (!v) return 0;
    unsigned on[3];
    for (int k = 0; k < 3; k++) on[k] = onset(hz(v->note_q8 + v->dub.iv[k] * 256), ncap);
    /* order: 1 de grave a agudo, −1 de agudo a grave */
    *order = on[0] < on[1] && on[1] < on[2] ? 1 : on[0] > on[1] && on[1] > on[2] ? -1 : 0;
    *d01 = ms(fabs((double)on[1] - on[0])); *d12 = ms(fabs((double)on[2] - on[1]));
    return 1;
}

int main(void)
{
    fg_box_init(&B, VMEM, 240, 240, 4, 1); fg_box_boot(&B); run(3000);
    if (B.seqmode) btn(FB_SEQ);
    sel(TT);
    for (int i = 0; i < 40 && strcmp(name(TT), "DUB"); i++) { fg_box_enc(&B, FE_ALGO, 1); run(30); }
    ok(!strcmp(name(TT), "DUB"), "SINTE C en DUB");
    btn(FB_ARP); btn(FB_ARP);                            /* (a la página ARP y de regreso: las blancas son notas) */
    page(0);
    unsigned m = B.s.model[TT];
    B.s.p[TT][m][0] = 101; B.Q.pbase[TT][m][0] = 101;    /* NOTA en C5: las tres notas lejos una de otra */
    page(0); for (int i = 0; i < 80; i++) knob(2, 1);    /* CORTE abierto */
    page(1); for (int i = 0; i < 130; i++) knob(0, -1);  /* sin ECO (que no se encime) */
    page(2); for (int i = 0; i < 130; i++) knob(0, -1);  /* ATAQUE 0: cada nota entra de golpe */
    B.s.scale = 0; B.Q.scale = 0;                        /* CROMÁTICA */

    /* ---- la página ---- */
    printf("-- la página\n");
    {
        char tag[16]; unsigned pn, np;
        page(3); fbx_page_tag(&B, tag, sizeof tag, &pn, &np);
        ok(B.pn == 3 && np == 4 && !strcmp(tag, "EDIT"), "con DUB, EDIT tiene 4 páginas: la 4 es TOCAR");
        ok(!strcmp(B.names[0], "MODO") && !strcmp(B.names[1], "VELOCIDAD") && !strcmp(B.names[2], "PATRÓN") && !strcmp(B.names[3], "INVERSIÓN"), "sus perillas: MODO VELOCIDAD PATRÓN INVERSIÓN");
        knob(0, 1); knob(0, 1); ok(!strcmp(B.ov.value, "RASGUEO ARRIBA"), "MODO un clic: RASGUEO ARRIBA");
        knob(1, 0); toca(1, 64); ok(!strcmp(B.ov.value, "60 MS"), "VELOCIDAD 64 en el rasgueo: 60 MS");
        toca(0, FGY_T_PULSO); toca(2, 2); ok(!strcmp(B.ov.value, "SKANK") && B.ov.pat == 0x1010, "PULSO 3: SKANK, con sus 16 pasos dibujados");
        toca(1, 48); ok(!strcmp(B.ov.value, "1/16"), "VELOCIDAD en PULSO: la división (1/16)");
        toca(0, FGY_T_BLOQUE); knob(2, 1); ok(!strcmp(B.ov.value, "SOLO PULSO Y ARPEGIO"), "PATRÓN en BLOQUE: SOLO PULSO Y ARPEGIO");
        toca(2, 0); toca(3, FGY_I_AUTO); ok(!strcmp(B.ov.value, "AUTO"), "INVERSIÓN: AUTO");
        toca(3, FGY_I_FUND);
        sel(7); page(3); unsigned pn2 = B.pn; fbx_page_tag(&B, tag, sizeof tag, &pn, &np); sel(TT);
        ok(np == 3 && pn2 != 3, "con otro motor, EDIT sigue con 3");
    }

    /* ---- RASGUEO ---- */
    printf("-- rasgueo\n");
    {
        double a, c; int o;
        int r = strum(FGY_T_ARRIBA, 64, &a, &c, &o);
        printf("      ARRIBA 60 ms: entre notas %.1f y %.1f ms\n", a, c);
        ok(r && o == 1 && fabs(a - 60.5) < 3 && fabs(c - 60.5) < 3, "RASGUEO ARRIBA, VELOCIDAD 64: de grave a agudo, 60 ms entre notas (±3)");
        r = strum(FGY_T_ARRIBA, 127, &a, &c, &o);
        printf("      ARRIBA 120 ms: entre notas %.1f y %.1f ms\n", a, c);
        ok(r && o == 1 && fabs(a - 120) < 3 && fabs(c - 120) < 3, "VELOCIDAD 127: 120 ms entre notas");
        r = strum(FGY_T_ABAJO, 32, &a, &c, &o);
        printf("      ABAJO 30 ms: entre notas %.1f y %.1f ms\n", a, c);
        ok(r && o == -1 && fabs(a - 30.2) < 3 && fabs(c - 30.2) < 3, "RASGUEO ABAJO, VELOCIDAD 32: de agudo a grave, 30 ms");
        int o1, o2;
        strum(FGY_T_ALTERNADO, 64, &a, &c, &o1); strum(FGY_T_ALTERNADO, 64, &a, &c, &o2);
        ok(o1 && o2 == -o1, "RASGUEO ALTERNADO: uno sube y el que sigue baja");
        toca(0, FGY_T_ARRIBA); silence(); fg_box_key(&B, W2K[0], 1); run(5);
        fgy_voice_t *v = voice();
        ok(v && v->dub.gn[0] > v->dub.gn[1] && v->dub.gn[1] > v->dub.gn[2], "las últimas notas del rasgueo, más suaves");
        fg_box_key(&B, W2K[0], 0); run(300);
        r = strum(FGY_T_ARRIBA, 0, &a, &c, &o);
        ok(r && a < 2 && c < 2, "VELOCIDAD 0: las tres juntas, como BLOQUE");
    }

    /* ---- ARPEGIO a tempo, desde el secuenciador ---- */
    printf("-- arpegio a tempo\n");
    {
        page(3); toca(0, FGY_T_ARPEGIO); toca(1, 48); toca(2, 0);   /* 1/16, SUBE */
        for (int i = 0; i < 30 && B.s.bpm != 120; i++) { for (int j = 0; j < 6 && !(B.page == PG_GLO && B.pn == 0); j++) btn(FB_GLO); fg_box_enc(&B, FE_K1, B.s.bpm > 120 ? -1 : 1); run(150); }
        printf("      TEMPO %u\n", B.s.bpm);
        ok(B.s.bpm == 120, "TEMPO 120");
        fg_track_t *tr = &B.Q.pat[B.Q.cur].tr[TT];
        for (unsigned s = 0; s < 32; s++) tr->st[s].v = 0;
        tr->len = 16; tr->st[0].v = 1; for (unsigned i = 0; i < 12; i++) tr->st[0].lk[i] = 255;
        for (unsigned t = 0; t < 8; t++) if (t != TT) B.mute |= (uint8_t)(1u << t);
        silence();
        ncap = 0; capon = 1; btn(FB_PLAY);
        run(300); fgy_voice_t *av = voice(); int aq[3] = {0, 0, 0};
        if (av) for (int k = 0; k < 3; k++) aq[k] = av->note_q8 + av->dub.iv[k] * 256;
        run(2000);
        btn(FB_PLAY); capon = 0; run(300);
        double step = (double)FG_SR * 60.0 / 120.0 / 4.0;
        /* las tres notas del acorde que suena */
        double f[3] = {hz(aq[0]), hz(aq[1]), hz(aq[2])};
        unsigned ch[64], seq[64], nch = hits(ch, 64);
        for (unsigned i = 0; i < nch; i++) seq[i] = (unsigned)pitch(ch[i], f);
        double sum = 0, mx = 0; unsigned nint = 0; int up = 1;
        for (unsigned i = 1; i < nch; i++) {
            double d = (double)ch[i] - ch[i - 1]; sum += d; nint++;
            double e = fabs(d - step); if (e > mx) mx = e;
            if (i < 16) up &= seq[i] == (seq[i - 1] + 1u) % 3u;   /* (en el compás 2 la nota vuelve a empezar) */
        }
        printf("      %u golpes en 2.3 s; cada %.1f ms (un dieciseisavo a 120 = %.1f ms), el que más se aleja %.1f ms\n",
               nch, nint ? ms(sum / nint) : 0.0, ms(step), ms(mx));
        printf("      notas:"); for (unsigned i = 0; i < nch && i < 20; i++) printf(" %u", seq[i]); printf("\n");
        ok(nch >= 18, "el arpegio sigue todo el compás (y el siguiente): una nota por dieciseisavo");
        ok(nint && fabs(sum / nint - step) < step * 0.01 && ms(mx) < 3.0, "cada nota cae en su dieciseisavo a 120 BPM (±1 %, ninguna a más de 3 ms)");
        ok(up && nch && seq[0] == 0, "SUBE: C, Eb, G, C… desde la de abajo");
        /* 1/8: el doble */
        page(3); toca(1, 16);
        silence(); ncap = 0; capon = 1; btn(FB_PLAY); run(2300); btn(FB_PLAY); capon = 0; run(300);
        nch = hits(ch, 64);
        sum = 0; nint = 0;
        for (unsigned i = 1; i < nch && i < 12; i++) { sum += (double)ch[i] - ch[i - 1]; nint++; }
        printf("      1/8: cada %.1f ms (%.1f esperados)\n", nint ? ms(sum / nint) : 0.0, ms(2 * step));
        ok(nint && fabs(sum / nint - 2 * step) < step * 0.02, "VELOCIDAD 1/8: una nota cada corchea");
    }

    /* ---- PULSO ---- */
    printf("-- pulso\n");
    {
        page(3); toca(0, FGY_T_PULSO); toca(1, 48); toca(2, 2);     /* SKANK: los pasos 5 y 13 */
        silence(); ncap = 0; capon = 1; btn(FB_PLAY); run(2100); btn(FB_PLAY); capon = 0; run(300);
        double step = (double)FG_SR * 60.0 / 120.0 / 4.0, e[16];
        for (unsigned s = 0; s < 16; s++) { e[s] = 0; unsigned a = (unsigned)(s * step); for (unsigned i = a; i < a + 1500 && i < ncap; i++) e[s] += (double)cap[i] * cap[i]; }
        double on = (e[4] + e[12]) / 2, off = 0; for (unsigned s = 0; s < 16; s++) if (s != 4 && s != 12 && s != 5 && s != 13) off += e[s] / 12;
        printf("      SKANK: golpes %.1f dB sobre los silencios\n", 10 * log10((on + 1) / (off + 1)));
        ok(on > 30 * off, "PULSO SKANK: el acorde suena en los pasos 5 y 13 del compás");
    }

    /* ---- DE LA ESCALA en C menor ---- */
    printf("-- de la escala\n");
    {
        B.s.scale = 1; B.Q.scale = 1; B.s.transp = 0; B.Q.transp = 0;   /* GLO: C MENOR */
        page(3); toca(0, FGY_T_BLOQUE); toca(3, FGY_I_FUND);
        page(0); for (int i = 0; i < 140; i++) knob(1, 1);
        ok(!strcmp(B.ov.value, "DE LA ESCALA"), "TIPO hasta el final: DE LA ESCALA");
        static const char *const NN[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
        static const uint8_t WANT[7][3] = {{0, 3, 7}, {2, 5, 8}, {3, 7, 10}, {5, 8, 0}, {7, 10, 2}, {8, 0, 3}, {10, 2, 5}};
        static const char *const CH[7] = {"Cm", "Ddim", "Eb", "Fm", "Gm", "Ab", "Bb"};
        int fine = 1;
        for (unsigned k = 0; k < 7; k++) {
            silence(); fg_box_key(&B, W2K[k], 1); run(10);
            fgy_voice_t *v = voice();
            unsigned pc[3] = {0, 0, 0};
            if (v) for (int i = 0; i < 3; i++) pc[i] = (unsigned)(((v->note_q8 >> 8) + v->dub.iv[i]) % 12);
            int good = v && pc[0] == WANT[k][0] && pc[1] == WANT[k][1] && pc[2] == WANT[k][2];
            /* y en el audio: las tres frecuencias suenan */
            if (v) { ncap = 0; capon = 1; run(120); capon = 0;
                     for (int i = 0; i < 3; i++) { double fq = hz(v->note_q8 + v->dub.iv[i] * 256), p = gz(fq, 1024, 4096), q = gz(fq * 1.03, 1024, 4096); good &= p > 20 * q; } }
            printf("      tecla %u: %s %s %s (%s)\n", k + 1, NN[pc[0]], NN[pc[1]], NN[pc[2]], CH[k]);
            fine &= good;
            fg_box_key(&B, W2K[k], 0); run(30);
        }
        ok(fine, "C menor: las teclas 1 a 7 dan Cm, Ddim, Eb, Fm, Gm, Ab y Bb (y se oyen las tres notas)");
        B.s.scale = 0; B.Q.scale = 0;
        silence(); fg_box_key(&B, W2K[2], 1); run(10);
        fgy_voice_t *v = voice();
        ok(v && v->dub.iv[1] - v->dub.iv[0] == 3 && v->dub.iv[2] - v->dub.iv[0] == 7, "CROMÁTICA: DE LA ESCALA toca un acorde menor");
        fg_box_key(&B, W2K[2], 0); run(30);
        B.s.scale = 1; B.Q.scale = 1;
    }

    /* ---- INVERSIÓN ---- */
    printf("-- inversión\n");
    {
        page(3); toca(3, FGY_I_PRIMERA);
        silence(); fg_box_key(&B, W2K[0], 1); run(10);
        fgy_voice_t *v = voice();
        ok(v && v->dub.iv[0] == 3 && v->dub.iv[1] == 7 && v->dub.iv[2] == 12, "1.ª: Eb G C (la de abajo sube una octava)");
        fg_box_key(&B, W2K[0], 0); run(30);
        toca(3, FGY_I_FUND);
        fg_synth_t *y = &B.E[TT].u.synth;
        silence(); fg_box_key(&B, W2K[0], 1); run(10); fg_box_key(&B, W2K[0], 0); run(30);   /* Cm, en fundamental */
        toca(3, FGY_I_AUTO);
        int16_t prev[3]; memcpy(prev, y->lastch, sizeof prev);
        fg_box_key(&B, W2K[3], 1); run(10);                                              /* Fm */
        v = voice();
        int ca = 0, cf = 0;
        static const int F0[3] = {0, 3, 7};
        if (v) for (int k = 0; k < 3; k++) { ca += abs(v->note_q8 + v->dub.iv[k] * 256 - prev[k]); cf += abs(v->note_q8 + F0[k] * 256 - prev[k]); }
        printf("      AUTO de Cm a Fm: inversión %u, mueve %d semitonos (en fundamental serían %d)\n", v ? v->dub.inv : 9, ca / 256, cf / 256);
        ok(v && v->dub.inv != FGY_I_FUND && ca < cf, "AUTO: de Cm a Fm elige la inversión que menos se mueve");
        fg_box_key(&B, W2K[3], 0); run(30);
        toca(3, FGY_I_FUND);
    }

    /* ---- por paso ---- */
    printf("-- MODO e INVERSIÓN por paso\n");
    {
        fg_track_t *tr = &B.Q.pat[B.Q.cur].tr[TT];
        for (unsigned s = 0; s < 32; s++) tr->st[s].v = 0;
        tr->st[0].v = 1; tr->st[8].v = 1;
        for (unsigned i = 0; i < 12; i++) tr->st[0].lk[i] = tr->st[8].lk[i] = 255;
        page(3); toca(0, FGY_T_BLOQUE);
        btn(FB_SEQ);
        fg_box_key(&B, W2K[8], 1); run(20); knob(0, 13); knob(3, 6); fg_box_key(&B, W2K[8], 0); run(20);
        btn(FB_SEQ);
        unsigned l = tr->st[8].lk[7];
        printf("      lock del paso 9: %02X\n", l);
        ok(l != 255 && (l & FGY_TLK) && FGY_TLK_M(l) == FGY_T_PULSO && FGY_TLK_I(l) == FGY_I_SEGUNDA, "REC + paso 9: MODO PULSO e INVERSIÓN 2.ª en el lock del paso");
        ok(B.s.toca[TT][0] == FGY_T_BLOQUE && B.s.toca[TT][3] == FGY_I_FUND, "la pista sigue en BLOQUE y FUNDAMENTAL");
        char lt[64]; fbx_lock_text(&B, TT, 7, (int)l, lt, sizeof lt);
        ok(!strcmp(lt, "MODO PULSO · INVERSIÓN 2.ª"), "en la lista de locks: MODO PULSO · INVERSIÓN 2.ª");
        silence(); fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0);
        unsigned m0 = 99, m8 = 99, i8 = 99;
        for (int i = 0; i < 2000 && (m0 == 99 || m8 == 99); i++) {
            run(1); fgy_voice_t *v = voice();
            if (v && B.pos[TT] < 8 && m0 == 99) m0 = v->dub.mode;
            if (v && v->dub.fc < 200 && B.pos[TT] >= 8 && m8 == 99) { m8 = v->dub.mode; i8 = v->dub.inv; }
        }
        btn(FB_PLAY); run(300);
        printf("      paso 1: modo %u; paso 9: modo %u inversión %u\n", m0, m8, i8);
        ok(m0 == FGY_T_BLOQUE && m8 == FGY_T_PULSO && i8 == FGY_I_SEGUNDA, "suena: el paso 1 en BLOQUE y el 9 en PULSO, 2.ª");
        uint8_t pp[8] = {0}, lk[8] = {255, 255, 255, 255, 255, 255, 255, (uint8_t)l};
        fg_seq_params(&B.Q, TT, 0x80, lk, pp);
        ok(pp[7] <= 127, "el visual no recibe el lock de TOCAR como NIVEL");
    }

    /* ---- el proyecto ---- */
    printf("-- proyecto v13 y v11\n");
    {
        static uint8_t buf[16384], b2[16384];
        page(3); toca(0, FGY_T_ARPEGIO); toca(1, 100); toca(2, 3); toca(3, FGY_I_ABIERTO);
        uint8_t keep[4]; memcpy(keep, B.s.toca[TT], 4);
        unsigned lk8 = B.Q.pat[B.Q.cur].tr[TT].st[8].lk[7];
        uint32_t n = fg_box_pack(&B, buf, sizeof buf);
        uint32_t hdr[2]; memcpy(hdr, buf, 8);
        ok((hdr[1] & 0xFFu) == 13u, "se guarda en v13");
        fg_box_init(&B, VMEM, 240, 240, 4, 1); run(100);
        ok(fg_box_unpack(&B, buf, n) == 0 && !memcmp(B.s.toca[TT], keep, 4) && B.Q.pat[B.Q.cur].tr[TT].st[8].lk[7] == lk8, "abre con TOCAR y el lock del paso");
        ok(!memcmp(B.tocap[TT], keep, 4), "y el audio lo tiene");
        /* la v11: sin TOCAR, y TIPO con 8 acordes (40 era QUINTA + 7, el tercero) */
        unsigned mm = B.s.model[TT];
        for (unsigned t = 0; t < 8; t++) { static const uint8_t T0[4] = {0, 40, 0, 0}; memcpy(B.s.toca[t], T0, 4); }
        B.s.p[TT][mm][1] = 40;
        B.Q.pat[B.Q.cur].tr[TT].st[0].lk[1] = 88;        /* un lock de TIPO: QUINTAS (el sexto) */
        fg_box_pack(&B, buf, sizeof buf);                /* (los patrones, iguales al de ahora: la v11 no trae TOCAR en ellos) */
        for (unsigned p = 0; p < FBX_NP; p++) B.kit[p] = B.kit[B.s.cur];
        n = fg_box_pack(&B, buf, sizeof buf);
        uint32_t i = 8 + offsetof(fbx_song_t, hand) + offsetof(fbx_song_t, eng) - offsetof(fbx_song_t, edited);
        i += 1u + 2u * buf[i] + 1u + sizeof B.s.env + sizeof B.s.gate;
        memcpy(hdr, buf, 8); hdr[1] = 11u | (hdr[1] & 0xFF00u) | (uint32_t)FBX_SONG_V11 << 16;
        memcpy(b2, hdr, 8); memcpy(b2 + 8, buf + 8, i - 8); memcpy(b2 + i, buf + i + sizeof B.s.toca + sizeof B.s.fxsel, n - i - sizeof B.s.toca - sizeof B.s.fxsel);   /* (sin TOCAR ni los FX de la v13) */
        fg_box_init(&B, VMEM, 240, 240, 4, 1); run(100);
        int r = fg_box_unpack(&B, b2, n - sizeof B.s.toca - sizeof B.s.fxsel);
        mm = B.s.model[TT];
        printf("      v11: TIPO 40 -> %u (%u), lock 88 -> %u (%u); TOCAR %u %u %u %u\n", B.s.p[TT][mm][1], fg_synth_dub_tipo(B.s.p[TT][mm][1]),
               B.Q.pat[B.Q.cur].tr[TT].st[0].lk[1], fg_synth_dub_tipo(B.Q.pat[B.Q.cur].tr[TT].st[0].lk[1]), B.s.toca[TT][0], B.s.toca[TT][1], B.s.toca[TT][2], B.s.toca[TT][3]);
        ok(r == 0 && fg_synth_dub_tipo(B.s.p[TT][mm][1]) == 2u, "un proyecto v11 abre con el mismo acorde (QUINTA + 7)");
        ok(fg_synth_dub_tipo(B.Q.pat[B.Q.cur].tr[TT].st[0].lk[1]) == 5u, "y su lock de TIPO también (QUINTAS)");
        ok(fg_synth_dub_tipo(B.kit[2].kp[TT][1]) == 2u, "y el sonido de los otros patrones");
        ok(B.s.toca[TT][0] == FGY_T_BLOQUE && B.s.toca[TT][3] == FGY_I_FUND, "la v11 toca en BLOQUE, como antes");
        int same = 1;
        for (unsigned t = 0; t < 8; t++) for (unsigned o = 0; o < 8; o++) same &= fg_synth_dub_tipo_v11(o * 16 + 8) == o * 128u / 9u + 7u && fg_synth_dub_tipo(fg_synth_dub_tipo_v11(o * 16u + (t * 2u))) == o;
        ok(same, "los 8 acordes de antes caen en el mismo acorde de ahora");
    }
    printf(bad ? "FALLAS: %d\n" : "todo bien\n", bad);
    return bad != 0;
}
