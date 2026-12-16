/* La envolvente de EDIT pág. 3 (ATAQUE, CAÍDA, SOSTÉN, SALIDA): una ganancia encima de la del motor. Solo puede bajar
 * el sonido, nunca alargarlo: lo que el motor ya no toca, la envolvente no lo revive. De fábrica no hace nada (ATAQUE 0,
 * CAÍDA y SALIDA al tope), así un proyecto viejo suena igual bit por bit.
 *   ATAQUE  0 inmediato; 1..127 de ~1 ms a ~8 s, en línea recta desde donde esté (otro golpe no la regresa a cero: sin clic)
 *   CAÍDA   1..126 lo que tarda en bajar 60 dB hacia SOSTÉN; 127 SIN CAÍDA (se queda arriba)
 *   SOSTÉN  0..127 el nivel mientras la nota se sostiene (en percusión no hay: la caída va a cero)
 *   SALIDA  1..126 lo que tarda en bajar 60 dB al soltar; 127 LA DEL MOTOR (no toca la cola)
 * Se calcula por tramo (lo que el host renderiza de corrido) y dentro del tramo la ganancia va en línea recta: las curvas
 * exponenciales en pedazos de ≤3 ms no se distinguen y el exponente se saca una vez por tramo, no por muestra. */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"

enum { FGA_ATT, FGA_DEC, FGA_REL };
typedef struct {
    int32_t ainc;                        /* ATAQUE: cuánto sube por muestra (Q30); 0 inmediato */
    uint32_t dr, rr;                     /* CAÍDA y SALIDA: exponente por muestra (Q24 de 10 octavas / su largo) */
    int32_t sus;                         /* SOSTÉN (Q30) */
    uint8_t on, dinf, rkeep;             /* on 0: neutra (no se toca nada); CAÍDA SIN CAÍDA; SALIDA la del motor */
} fg_adsr_k_t;
typedef struct { int32_t lv; uint8_t st; } fg_adsr_t;

/* lo que dura un valor de la perilla, en ms: 2^(v·13/126), de 1 ms a 8.2 s */
static inline uint32_t fg_adsr_ms(unsigned v)
{
    if (!v) return 0;
    if (v > 126u) v = 126u;
    return (fg_exp2_q16(v * 13u * 65536u / 126u) + 32768u) >> 16;
}
static inline uint32_t fg_adsr_rate(unsigned v, uint32_t sr)
{
    uint32_t n = fg_adsr_ms(v ? v : 1u) * sr / 1000u;
    return (10u << 24) / (n ? n : 1u);
}
/* p: ATAQUE, CAÍDA, SOSTÉN, SALIDA (0..127). perc: sin nota que se suelte (pistas 1–4): SOSTÉN 0 y sin SALIDA */
static inline void fg_adsr_set(fg_adsr_k_t *k, const uint8_t *p, int perc, uint32_t sr)
{
    unsigned a = p[0], d = p[1], s = p[2], r = p[3];
    k->dinf = d >= 127u; k->rkeep = perc || r >= 127u;
    k->sus = perc ? 0 : s >= 127u ? FG_ONE30 : (int32_t)(s * 8454660u);   /* (2^30/127, sin división de 64 bits) */
    k->dr = fg_adsr_rate(d, sr); k->rr = fg_adsr_rate(r, sr);
    { uint32_t n = fg_adsr_ms(a) * sr / 1000u; k->ainc = a ? (int32_t)((uint32_t)FG_ONE30 / (n ? n : 1u)) : 0; }
    k->on = !(a == 0u && (k->dinf || (!perc && s >= 127u)) && k->rkeep);
}
/* 2^(−e·n) en Q30, con e el exponente por muestra (Q24) */
static inline int32_t fg_adsr_k(uint32_t e, unsigned n)
{
    uint64_t x = ((uint64_t)e * n) >> 8;                    /* Q16 */
    if (x >= (14u << 16)) return 0;
    return (int32_t)fg_exp2_q16((14u << 16) - (uint32_t)x);
}
/* un golpe: el ataque sale desde donde está (o arriba de una vez si es inmediato) */
static inline void fg_adsr_trig(fg_adsr_t *e, const fg_adsr_k_t *k)
{
    if (!k->ainc) { e->lv = FG_ONE30; e->st = FGA_DEC; } else e->st = FGA_ATT;
}
/* avanza n muestras y devuelve el nivel al final del tramo (e->lv antes de llamar es el del principio) */
static inline int32_t fg_adsr_next(const fg_adsr_k_t *k, fg_adsr_t *e, unsigned n)
{
    int32_t lv = e->lv;
    if (e->st == FGA_ATT) {
        int64_t v = (int64_t)lv + (int64_t)k->ainc * n;
        if (!k->ainc || v >= FG_ONE30) { v = FG_ONE30; e->st = FGA_DEC; }
        lv = (int32_t)v;
    } else if (e->st == FGA_DEC) {
        if (!k->dinf && lv != k->sus) lv = k->sus + fg_mul30(lv - k->sus, fg_adsr_k(k->dr, n));
    } else if (!k->rkeep) {
        lv = fg_mul30(lv, fg_adsr_k(k->rr, n));
        if (lv < 1024) lv = 0;                              /* (~−120 dB) */
    }
    e->lv = lv;
    return lv;
}
/* la ganancia de g0 a g1 en línea recta sobre x[0..n) (igual a uno: no se toca, así lo neutro es bit por bit igual) */
static inline void fg_adsr_apply(int32_t *x, unsigned n, int32_t g0, int32_t g1)
{
    if (g0 == FG_ONE30 && g1 == FG_ONE30) return;
    int32_t g = g0, d = (g1 - g0) / (int32_t)(n ? n : 1u);   /* (en 32 bits: el aparato no tiene división de 64 con signo) */
    for (unsigned i = 0; i < n; i++) { g += d; x[i] = (int32_t)(((int64_t)x[i] * g) >> 30); }
}
