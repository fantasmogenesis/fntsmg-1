/* 0.11, formato 11: la envolvente de EDIT pág. 3 (ATAQUE, CAÍDA, SOSTÉN, SALIDA) y el gate con patrones de FX pág. 3.
 * La envolvente de fábrica no toca el audio: no corre en ninguna pista, y en la percusión encendida a la fuerza con sus
 * valores de fábrica suena igual, muestra por muestra, que apagada (en los motores de notas, desde la 0.11 d, encendida
 * es una ADSR que manda el volumen: v12_test). Un proyecto v10 abre con la de fábrica y suena igual que el mismo en v11 */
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
static double e[8], em, acc;                                    /* la energía de cada pista y la de la salida */
static void run(unsigned ms)
{
    static int32_t o[2 * FG_BLOCK];
    for (unsigned i = 0; i < ms; i++) {
        B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0;
        while (acc >= FG_BLOCK) {
            acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK);
            for (unsigned k = 0; k < 2 * FG_BLOCK; k++) { hash = (hash ^ (uint32_t)o[k]) * 16777619u; em += (double)o[k] * o[k]; }
            for (unsigned t = 0; t < 8; t++) for (unsigned k = 0; k < FG_BLOCK; k++) e[t] += (double)B.trk[t][k] * B.trk[t][k];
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
/* abre el proyecto, (a la fuerza: la envolvente encendida con lo que tenga) y toca 3 s; devuelve la huella */
static uint32_t play(const uint8_t *buf, uint32_t n, int force)
{
    fresh(7); acc = 0;                                     /* (los bloques caen en los mismos milisegundos) */
    if (fg_box_unpack(&B, buf, n)) return 0;
    run(2);                                                /* (el audio ya recibió la envolvente de cada pista) */
    if (force) for (unsigned t = 0; t < 8; t++) if (!(B.Q.kind[t] & FG_SEQ_REL)) B.envk[t].on = 1;   /* (la percusión) */
    B.playing = 0; fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0);
    hash = 2166136261u; memset(e, 0, sizeof e); em = 0; run(3000);
    return hash;
}
/* el mismo proyecto en v10: sin la envolvente ni el gate (36 bytes después de la fuente del SIDECHAIN) */
static uint32_t to_v10(const uint8_t *a, uint32_t n, uint8_t *o)
{
    uint32_t i = 8 + offsetof(fbx_song_t, hand) + offsetof(fbx_song_t, eng) - offsetof(fbx_song_t, edited);
    uint32_t cut = sizeof ((fbx_song_t *)0)->env + sizeof ((fbx_song_t *)0)->gate + sizeof ((fbx_song_t *)0)->toca + sizeof ((fbx_song_t *)0)->fxsel;   /* (y TOCAR, de la v12, y los FX de cada blanca, de la v13) */
    i += 1u + 2u * a[i] + 1u;
    uint32_t hdr[2]; memcpy(hdr, a, 8);
    hdr[1] = 10u | (hdr[1] & 0xFF00u) | (uint32_t)FBX_SONG_V10 << 16;
    memcpy(o, hdr, 8); memcpy(o + 8, a + 8, i - 8);
    memcpy(o + i, a + i + cut, n - i - cut);
    return n - cut;
}
static int neutral(const uint8_t v[4]) { return v[0] == 0 && v[1] == 127 && v[2] == 127 && v[3] == 127; }

int main(void)
{
    static uint8_t buf[16384], b2[16384];
    fresh(1); run(500);
    uint32_t n = fg_box_pack(&B, buf, sizeof buf);
    uint32_t hdr[2]; memcpy(hdr, buf, 8);
    ok((hdr[1] & 0xFFu) == 13u && hdr[1] >> 16 == sizeof(fbx_song_t), "se guarda en v13");
    int nt = 1;
    for (unsigned t = 0; t < 8; t++) nt &= neutral(B.s.env[t]);
    for (unsigned p = 0; p < FBX_NP; p++) for (unsigned t = 0; t < 8; t++) nt &= neutral(B.kit[p].env[t]);
    ok(nt && B.s.gate[0] == 0, "de fábrica: envolvente neutra en la canción y en cada patrón, gate apagado");

    /* ---- la envolvente de fábrica no toca el audio ---- */
    uint32_t h0 = play(buf, n, 0);
    double e0[8], em0 = em; memcpy(e0, e, sizeof e);
    int off = 1;
    for (unsigned t = 0; t < 8; t++) off &= !B.envk[t].on;
    ok(off, "con la de fábrica la envolvente no corre en ninguna pista");
    uint32_t h1 = play(buf, n, 1);
    printf("      huella apagada %08x, encendida a la fuerza %08x\n", h0, h1);
    ok(h0 && h0 == h1, "percusión encendida a la fuerza con los valores de fábrica: suena igual, muestra por muestra");

    /* ---- v10: abre con la de fábrica y suena igual ---- */
    uint32_t n10 = to_v10(buf, n, b2);
    uint32_t h10 = play(b2, n10, 0);
    printf("      huella v11 %08x, v10 %08x\n", h0, h10);
    ok(h10 && h10 == h0, "el mismo proyecto en v10 abre y suena igual");
    nt = 1;
    for (unsigned t = 0; t < 8; t++) nt &= neutral(B.s.env[t]);
    ok(nt && B.s.gate[0] == 0 && B.s.gate[1] == 1 && B.s.gate[2] == 127, "v10: envolvente y gate de fábrica");

    /* ---- una envolvente corta: BOMBO (ataque y caída) y SINTE A (ADSR) ---- */
    fresh(7); fg_box_unpack(&B, buf, n); run(2);
    static const uint8_t EK[4] = {0, 40, 0, 127}, ES[4] = {0, 50, 0, 30}, EA[4] = {110, 127, 127, 127};
    memcpy(B.s.env[0], EK, 4); memcpy(B.s.env[4], ES, 4); memcpy(B.s.env[5], EA, 4);
    for (unsigned p = 0; p < FBX_NP; p++) { memcpy(B.kit[p].env[0], EK, 4); memcpy(B.kit[p].env[4], ES, 4); memcpy(B.kit[p].env[5], EA, 4); }
    uint32_t n2 = fg_box_pack(&B, b2, sizeof b2);
    uint32_t h2 = play(b2, n2, 0);
    ok(!memcmp(B.s.env[0], EK, 4) && !memcmp(B.s.env[4], ES, 4) && !memcmp(B.kit[3].env[5], EA, 4), "se guarda y abre igual (canción y patrones)");
    ok(B.envk[0].on && B.envk[4].on && B.envk[5].on && !B.envk[1].on, "corre solo en las pistas que la tienen");
    printf("      energía BOMBO %.3g -> %.3g, SINTE A %.3g -> %.3g, SINTE B %.3g -> %.3g\n", e0[0], e[0], e0[4], e[4], e0[5], e[5]);
    ok(h2 != h0, "suena distinto");
    ok(e[0] < e0[0] * 0.9 && e[4] < e0[4] * 0.9, "la caída corta le quita cuerpo al BOMBO y al SINTE A");
    ok(e[5] < e0[5], "el ataque lento le quita golpe al SINTE B");
    int same = 1;
    for (unsigned t = 1; t < 8; t++) if (t != 4 && t != 5) same &= e[t] == e0[t];
    ok(same, "las demás pistas suenan igual");

    /* ---- el gate: PATRÓN 1, 1/16, todo cerrado, todas las pistas ---- */
    fresh(7); fg_box_unpack(&B, buf, n); run(2);
    B.s.gate[0] = 1; B.s.gate[1] = 1; B.s.gate[2] = 127; B.s.gate[3] = 0;
    n2 = fg_box_pack(&B, b2, sizeof b2);
    uint32_t h3 = play(b2, n2, 0);
    printf("      energía de la salida %.3g -> con gate %.3g\n", em0, em);
    ok(B.MX.gon && B.s.gate[0] == 1, "se guarda y abre con el gate encendido");
    ok(h3 != h0 && em < em0 * 0.8, "el gate corta la salida");
    B.s.gate[3] = 3; n2 = fg_box_pack(&B, b2, sizeof b2);
    play(b2, n2, 0);
    ok(B.MX.gon && B.MX.gmask == 0xF0, "GATE PISTAS en SINTES: solo las pistas 5–8");

    printf(bad ? "FALLAS: %d\n" : "todo bien\n", bad);
    return bad != 0;
}
