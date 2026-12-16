/* 0.10, formato 10 (#12 fase B, fase 2): el motor de cada lugar (s.eng), la fuente del SIDECHAIN (s.duck_src), el ARP
 * de las pistas 1–4 en el sonido de cada patrón y el banco de sonidos por motor (UB v4). Un proyecto v9 abre con los
 * motores de siempre y suena igual que el mismo en v10; un lugar con otro motor suena con ese motor */
#include <stdio.h>
#include <string.h>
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
static int bad;
static uint32_t hash;
static double e4;                                          /* la energía de la pista 5 (SINTE A) */
static void run(unsigned ms)
{
    static int32_t o[2 * FG_BLOCK]; static double acc;
    for (unsigned i = 0; i < ms; i++) {
        B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0;
        while (acc >= FG_BLOCK) {
            acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK);
            for (unsigned k = 0; k < 2 * FG_BLOCK; k++) hash = (hash ^ (uint32_t)o[k]) * 16777619u;
            for (unsigned k = 0; k < FG_BLOCK; k++) e4 += (double)B.trk[4][k] * B.trk[4][k];
        }
        fg_box_idle(&B);
    }
}
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "bien " : "FALLA", what); bad += !c; }
static void fresh(uint32_t seed)
{
    memset(SLOTN, 0, sizeof SLOTN);
    B.store_write = s_write; B.store_read = s_read; B.store_has = s_has;
    fg_box_init(&B, VMEM, 240, 240, 4, seed); fg_box_boot(&B);
}
/* el mismo proyecto en v9: cabecera, la canción con su byte de relleno y sin los motores; el sonido de cada patrón
 * igual al de la canción (16 registros de un byte, iguales en las dos versiones) */
static uint32_t to_v9(const uint8_t *a, uint32_t n, uint8_t *o)
{
    uint32_t c1 = offsetof(fbx_song_t, hand), c2 = offsetof(fbx_song_t, eng) - offsetof(fbx_song_t, edited), i = 8, k = 8;
    uint32_t hdr[2]; memcpy(hdr, a, 8);
    hdr[1] = 9u | (hdr[1] & 0xFF00u) | (uint32_t)FBX_SONG_V9 << 16;
    memcpy(o, hdr, 8);
    memcpy(o + k, a + i, c1 + c2); k += c1 + c2; i += c1 + c2;
    o[k++] = 0;                                            /* (relleno) */
    i += 1u + 2u * a[i] + 1u + sizeof ((fbx_song_t *)0)->env + sizeof ((fbx_song_t *)0)->gate + sizeof ((fbx_song_t *)0)->toca + sizeof ((fbx_song_t *)0)->fxsel;   /* (los motores, la fuente del SIDECHAIN, en v11 la envolvente y el gate, en v12 TOCAR, en v13 los FX de cada blanca) */
    memcpy(o + k, a + i, n - i); k += n - i;
    return k;
}

int main(void)
{
    static uint8_t buf[16384], b9[16384];
    fresh(1); run(500);

    /* ---- de fábrica: v10, ida y vuelta ---- */
    uint32_t n = fg_box_pack(&B, buf, sizeof buf);
    uint32_t hdr[2]; memcpy(hdr, buf, 8);
    printf("      proyecto de fábrica: %u bytes, cabecera v%u, canción %u B\n", n, hdr[1] & 0xFFu, hdr[1] >> 16);
    ok((hdr[1] & 0xFFu) == 13u && hdr[1] >> 16 == sizeof(fbx_song_t), "se guarda en v13");
    ok(buf[8 + offsetof(fbx_song_t, hand) + offsetof(fbx_song_t, eng) - offsetof(fbx_song_t, edited)] == 0, "con los motores de siempre no guarda ningún lugar");
    ok(B.s.duck_src == 0, "la fuente del SIDECHAIN es la pista 1");

    /* ---- v9: abre con los motores de siempre y suena igual ---- */
    uint32_t n9 = to_v9(buf, n, b9);
    fresh(7); ok(fg_box_unpack(&B, buf, n) == 0, "abre el v10");
    B.playing = 0; fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0);
    hash = 2166136261u; run(3000); uint32_t h10 = hash;
    fresh(7); ok(fg_box_unpack(&B, b9, n9) == 0, "abre el mismo en v9");
    fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0);
    hash = 2166136261u; run(3000); uint32_t h9 = hash;
    printf("      huella v10 %08x, v9 %08x\n", h10, h9);
    ok(h10 == h9, "los dos suenan igual, muestra por muestra");
    int def = 1;
    static const char *const NM[8][2] = {{"BARRIDO", "IMPACTO"}, {"CAJA", "PALMAS"}, {"GRANIZO", "METÁLICO"}, {"GOTA", "PLACA"},
                                         {"SH", "SAMPLE"}, {"ÁCIDO", "CUATRO"}, {"FM", "ÓRGANO"}, {"DUB", "FASE"}};
    static const uint8_t SL[8][2] = {{0, 3}, {0, 4}, {0, 3}, {0, 4}, {0, 8}, {1, 9}, {2, 15}, {6, 14}};
    for (unsigned t = 0; t < 8; t++) for (unsigned j = 0; j < 2; j++) if (strcmp(fbx_model_name(&B, t, SL[t][j]) + 1, NM[t][j])) { def = 0; printf("      pista %u lugar %u: %s\n", t + 1, SL[t][j], fbx_model_name(&B, t, SL[t][j]) + 1); }
    ok(def && B.s.duck_src == 0, "v9: cada lugar con su motor de siempre (DEFMAP)");
    fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0); run(50);

    /* ---- un lugar con otro motor: IMPACTO (de la percusión) en el lugar 4 de SINTE A ---- */
    fresh(3);
    B.s.eng[4][3] = 2;                                     /* (E_IMPACTO; el lugar 3 era CUERDAS, que salió) */
    B.s.duck_src = 255;
    B.s.arp[0][1] = 3;                                     /* ARP de BOMBO en el sonido del patrón que suena */
    B.kit[2].arpd[1][2] = 2;                               /* y el de la CAJA en el del patrón 3 */
    B.s.model[4] = 3; B.s.p[4][3][0] = 70;
    n = fg_box_pack(&B, buf, sizeof buf);
    fresh(4); ok(fg_box_unpack(&B, buf, n) == 0, "abre el v10 con un lugar cambiado");
    ok(B.s.eng[4][3] == 2 && B.s.eng[4][4] == 17, "el lugar cambiado sigue cambiado y los demás igual");
    ok(B.s.model[4] == 3 && !strcmp(fbx_model_name(&B, 4, 3) + 1, "IMPACTO"), "SINTE A tiene IMPACTO (ya no pasa a TABLA: no salió)");
    ok(B.E[4].k == FBX_EK_CAND && B.E[4].u.cand.model == FGC_IMPACTO, "y el motor que suena en la pista es IMPACTO");
    ok(B.s.duck_src == 255, "la fuente del SIDECHAIN: ninguna");
    ok(B.s.arp[0][1] == 3 && B.kit[2].arpd[1][2] == 2 && B.kit[1].arpd[1][2] != 2, "el ARP de las pistas 1–4 de cada patrón");
    e4 = 0; fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0); run(2500);
    printf("      energía de SINTE A con IMPACTO: %.3g\n", e4);
    ok(e4 > 1e6, "IMPACTO suena en SINTE A");
    fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0); run(50);

    /* ---- el banco: uno de la v3 (lugar) pasa a la v4 (motor) ---- */
    memset(SLOTN, 0, sizeof SLOTN);
    static const uint8_t U3[] = {0x83, 2, 4, 1, 'A', 'C', 'I', 'D', 'O', ' ', '1', 0, 0, 0, 0, 40, 30, 110, 90, 60, 100, 40, 64,
                                 1, 1, 'A', 'P', 'L', 'A', 'U', 'S', 'O', 0, 0, 0, 0, 50, 50, 50, 50, 50, 50, 50, 64};
    memcpy(SLOT[FBX_UBANK_SLOT], U3, sizeof U3); SLOTN[FBX_UBANK_SLOT] = sizeof U3;
    B.store_write = s_write; B.store_read = s_read; B.store_has = s_has;
    fg_box_init(&B, VMEM, 240, 240, 4, 5); fg_box_boot(&B); run(500);
    const uint8_t *u = SLOT[FBX_UBANK_SLOT];
    printf("      banco escrito: v%u, %u sonidos, [%u %u] [%u %u]\n", u[0] & 0x7Fu, u[1], u[2], u[3], u[23], u[24]);
    ok(u[0] == 0x85 && u[1] == 2 && u[2] == 4 && u[3] == 14 && u[23] == 1 && u[24] == 4, "banco v3 a v5: SINTE A lugar 1 es ÁCIDO (14), CAJA lugar 1 es APLAUSO (4)");
    while (B.sel != 4) { fg_box_enc(&B, FE_SELECT, 1); run(5); }
    B.s.model[4] = 1; run(20);
    char ov[64] = "";
    for (int k = 0; k < 30; k++) { fg_box_enc(&B, FE_PRESET, 1); run(10); if (!strcmp(B.ov.value + (B.ov.value[0] == 1), "ACIDO 1")) { strcpy(ov, B.ov.value + 1); break; } }
    ok(!strcmp(ov, "ACIDO 1"), "y sale en la lista de PRESET de ÁCIDO");

    printf(bad ? "FALLAS: %d\n" : "todo bien\n", bad);
    return bad != 0;
}
