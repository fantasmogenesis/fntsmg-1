/* #12, fase 4: cualquier motor en cualquier pista. ALGO ofrece los 26 en todas; un sinte en el BOMBO toca notas, sostiene
 * y arpegia, y se dibuja como sinte; una CAJA 909 en SINTE B es un golpe con NOTE REPEAT y sale por MIDI como caja; la
 * fuente del SIDECHAIN se elige (GLO pág. 4) y SIN BOMBO calla esa pista; SOLO BATERÍA calla los motores de notas;
 * deshacer regresa el motor, y el proyecto se guarda y abre igual (un motor en el lugar 5 del BOMBO) */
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
int main(void)
{
    fg_box_init(&B, VMEM, 240, 240, 4, 1); fg_box_boot(&B); run(3000);
    if (B.seqmode) btn(FB_SEQ);
    B.mnotes_out = 1;                                    /* (las notas MIDI de salida, del lado del audio) */

    /* de fábrica: lo que el secuenciador sabe de cada pista es lo de siempre */
    int f = 1;
    for (unsigned t = 0; t < 8; t++) f &= ((B.Q.kind[t] & FG_SEQ_REL) != 0) == (t >= 4) && (t < 4 || (B.Q.kind[t] & FG_SEQ_NOTAS));
    ok(f, "de fábrica: las pistas 1–4 son golpes y las 5–8 notas");
    ok(B.MX.ksrc == 0 && B.Q.kick == 0, "de fábrica: el SIDECHAIN sale del BOMBO");

    /* ÁCIDO en el BOMBO */
    ok(pick(0, "ÁCIDO"), "ALGO llega a ÁCIDO en el BOMBO");
    unsigned m0 = B.s.model[0];
    ok(m0 >= 4 && B.s.eng[0][m0] != 255, "ocupa un lugar libre del BOMBO");
    ok((B.Q.kind[0] & FG_SEQ_REL) && B.E[0].k == FBX_EK_SYNTH, "el BOMBO toca notas con el motor de sinte");
    zero(); fg_box_key(&B, W2K[0], 1); run(400); double held = et[0];
    fg_box_key(&B, W2K[0], 0); run(600); zero(); run(300); double after = et[0];
    ok(held > 1e9 && after < held * 1e-3, "suena mientras se sostiene la tecla y se calla al soltarla");
    { unsigned n0 = B.vis.nents; fg_box_key(&B, W2K[2], 1); run(60); fg_box_key(&B, W2K[2], 0); run(200);
      ok(B.vis.nents && B.vis.ents[B.vis.nents - 1].k == 4 && B.vis.ents[B.vis.nents - 1].t == 0 && B.vis.nents >= n0, "se dibuja como sinte, en el carril del BOMBO"); }
    page(FB_ARP, 0);
    knob(FE_K1, 1, "ARRIBA");
    ok(((B.s.arp_on >> 0) & 1u) && !strcmp(B.ov.value, "ARRIBA"), "el BOMBO tiene ARP (MODO ARRIBA)");
    zero(); fg_box_key(&B, W2K[0], 1); fg_box_key(&B, W2K[2], 1); run(1000); fg_box_key(&B, W2K[0], 0); fg_box_key(&B, W2K[2], 0); run(300);
    { unsigned c = 0; for (unsigned k = 0; k < 128; k++) c += nnote[0][k] != 0;
      printf("      ARP en el BOMBO: %u notas en 1 s, %u alturas:", non[0], c); for (unsigned k = 0; k < 128; k++) if (nnote[0][k]) printf(" %u", k); printf("\n");
      unsigned lo = 0, hi = 0; for (unsigned k = 0; k < 128; k++) if (nnote[0][k]) { if (!lo) lo = k; hi = k; }
      ok(non[0] >= 6 && c == 2 && hi - lo == 3u, "el ARP del BOMBO arpegia las dos notas (por MIDI, 3 semitonos aparte: MENOR)"); }
    knob(FE_K1, -1, "NO");

    /* CAJA 909 en SINTE B: un golpe */
    ok(pick(5, "CAJA 909"), "ALGO llega a CAJA 909 en SINTE B");
    ok(!(B.Q.kind[5] & (FG_SEQ_REL | FG_SEQ_NOTAS)) && B.E[5].k == FBX_EK_CAND, "SINTE B es un golpe");
    zero(); fg_box_key(&B, W2K[3], 1); run(100); fg_box_key(&B, W2K[3], 0); run(400);
    ok(non[5] == 1 && nnote[5][38] == 1, "por MIDI sale como caja (38)");
    page(FB_ARP, 0);
    knob(FE_K1, 1, "SÍ");
    ok(((B.s.arp_on >> 5) & 1u) && !strcmp(B.ov.label, "REPETIR NOTA") && !strcmp(B.ov.value, "SÍ"), "la página del ARP es NOTE REPEAT");
    fg_box_enc(&B, FE_K3, 1); run(100); fg_box_enc(&B, FE_K3, 1); run(100); fg_box_enc(&B, FE_K3, 1); run(100);
    ok(B.s.arp[5][2] == 0, "sin octavas");
    zero(); fg_box_key(&B, W2K[3], 1); run(1000); fg_box_key(&B, W2K[3], 0); run(300);
    printf("      NOTE REPEAT: %u golpes en 1 s a %u BPM (1/16)\n", non[5], B.s.bpm);
    ok(non[5] >= 6 && nnote[5][38] == non[5], "sostener la tecla repite el golpe al RITMO");
    knob(FE_K1, -1, "NO");

    /* la fuente del SIDECHAIN */
    page(FB_GLO, 3);
    knob(FE_K1, 1, "PISTA 5");
    ok(B.s.duck_src == 4 && B.MX.ksrc == 4 && B.Q.kick == 4 && !strcmp(B.ov.value, "PISTA 5"), "GLO pág. 4: el SIDECHAIN sale de la PISTA 5");
    knob(FE_K1, 1, "NINGUNA");
    ok(B.s.duck_src == 255 && B.MX.ksrc == 255 && !strcmp(B.ov.value, "NINGUNA"), "y puede no salir de ninguna");
    knob(FE_K1, -1, "BOMBO");
    ok(B.s.duck_src == 0, "de regreso al BOMBO");

    /* el secuenciador sabe qué pistas tocan notas (la CAJA 909 de SINTE B no; el ÁCIDO del BOMBO sí) */
    ok((B.Q.kind[0] & FG_SEQ_NOTAS) && !(B.Q.kind[5] & FG_SEQ_NOTAS), "el papel de cada pista llega al secuenciador");

    /* deshacer el motor */
    sel(1); unsigned c0 = B.s.model[1];
    pick(1, "FM"); unsigned cm = B.s.model[1], ce = B.s.eng[1][cm];
    fg_box_button(&B, FB_HOME, 1); fg_box_button(&B, FB_OCTDN, 1); fg_box_button(&B, FB_OCTDN, 0); fg_box_button(&B, FB_HOME, 0); run(100);
    ok(B.s.model[1] == c0 && !strcmp(name(1), "CAJA") , "deshacer regresa el motor de la CAJA");
    fg_box_button(&B, FB_HOME, 1); fg_box_button(&B, FB_OCTUP, 1); fg_box_button(&B, FB_OCTUP, 0); fg_box_button(&B, FB_HOME, 0); run(100);
    ok(B.s.model[1] == cm && B.s.eng[1][cm] == ce && !strcmp(name(1), "FM"), "y rehacer lo vuelve a poner");

    /* se guarda y abre: el ÁCIDO del BOMBO en su lugar */
    uint32_t n = fg_box_pack(&B, buf, sizeof buf);
    fg_box_init(&B, VMEM, 240, 240, 4, 1); fg_box_boot(&B); run(500);
    int r = fg_box_unpack(&B, buf, n); run(200);
    ok(r == 0 && B.s.model[0] == m0 && !strcmp(name(0), "ÁCIDO") && (B.Q.kind[0] & FG_SEQ_REL) && B.E[0].k == FBX_EK_SYNTH, "el proyecto abre con ÁCIDO en el BOMBO (lugar 5 o más)");
    ok(!strcmp(name(5), "CAJA 909") && B.E[5].k == FBX_EK_CAND, "y CAJA 909 en SINTE B");

    printf(bad ? "FALLAS %d\n" : "todo bien\n", bad);
    return bad;
}
