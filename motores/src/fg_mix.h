/* Mezcladora y efectos: 8 pistas mono -> volumen, paneo, envíos a delay y reverb; bus maestro con
 * filtro DJ, drive, compresor y limitador; performance FX que se pueden sostener varios a la vez. */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"

#define FG_TRACKS 8
#ifndef FG_DLY_HALF
#define FG_DLY_HALF 1                     /* 1: el delay corre a 22 kHz: el doble de tiempo por la misma memoria, ecos sin >11 kHz */
#endif
#ifndef FG_DLEN
#define FG_DLEN 16384u                    /* delay por lado (potencia de 2): 0.74 s a 22 kHz (FG_DLY_HALF) */
#endif

enum { FGX_VOL, FGX_PAN, FGX_DLY, FGX_REV, FGX_FILT, FGX_WIDTH, FGX_SAT, FGX_DUCK, FGX_STRIP };   /* por pista, 0..127 */
#define FGX_WD 256                        /* ANCHO: un retardo corto de la pista a un lado (hasta 5.8 ms) */
enum { FGF_DTIME, FGF_DFB, FGF_DTONE, FGF_RSIZE, FGF_RTONE, FGF_FILT, FGF_DRIVE, FGF_COMP, FGF_N };   /* maestro */
enum {                                    /* performance FX (bits): varios a la vez */
    FGP_BITS = 1u << 0, FGP_GATE = 1u << 1, FGP_DUB = 1u << 2, FGP_SBF = 1u << 3, FGP_REVW = 1u << 4, FGP_SWEEP = 1u << 5,
    /* de cinta: repiten el último pedazo de lo que acaba de sonar */
    FGP_STUT16 = 1u << 6, FGP_STUT32 = 1u << 7, FGP_STUT16T = 1u << 8,
    FGP_LOCUT = 1u << 9, FGP_PHASER = 1u << 10,
    FGP_SCATTER = 1u << 11,               /* (de cinta también: pedazos revueltos de lo último que sonó) */
    FGP_HICUT = 1u << 12,                 /* SIN AGUDOS: el pasabajos del BARRIDO quieto (K1 dónde, K2 la resonancia) */
};
#define FGP_TAPE (FGP_STUT16 | FGP_STUT32 | FGP_STUT16T)
#define FGP_NBITS 13                      /* cuántos bits hay (SIN AGUDOS guarda sus perillas fuera de la mezcladora) */
#define FGP_NK 12                         /* cuántos bits: cada uno con sus dos perillas */
#define FGP_BEAT (FGP_SWEEP | FGP_PHASER)   /* los que siguen al tiempo (bph) */
#define FGP_TIMED (FGP_BEAT | FGP_GATE | FGP_TAPE | FGP_SCATTER)   /* los que caen en la rejilla del secuenciador mientras toca */
#ifndef FG_CAP
#define FG_CAP 16384u                     /* lo que acaba de sonar: 0.37 s (potencia de 2) */
#endif

typedef struct {
    uint8_t v[FGX_STRIP], mute, solo;
    fg_svf_t sv;                          /* FILTRO de la pista (64: abierto); su corte y amortiguación */
    int32_t ff, fq, ff_t;                 /* (ff va hacia ff_t en ~6 ms: girar la perilla barre, no brinca) */
    uint8_t fside;                        /* 0 abierto, 1 graves, 2 agudos */
    int32_t xrev;                         /* envío extra a la reverb que pide el motor (TEXTURA: LAVADO), Q15 */
    int16_t wd[FGX_WD];
    uint8_t ww;
    int32_t gain;                         /* ganancia actual Q15 (sin saltos) */
    int32_t mgain;                        /* silencio / solo, Q15 sin saltos: se aplica a la pista misma (así sale callada por USB) */
    int32_t peak;                         /* pico posfader del último bloque: para los visuales */
} fg_strip_t;

#ifndef FG_REV_HALF
#define FG_REV_HALF 1                     /* 1: la reverb corre a 22 kHz: la mitad de CPU y de memoria, cola sin >11 kHz */
#endif
#define FG_REV_DIV (FG_REV_HALF ? 2 : 1)

typedef struct {
    int16_t buf[1557 / FG_REV_DIV];
    uint16_t len, pos;
    int32_t lp;
} fg_comb_t;
typedef struct { int16_t buf[579 / FG_REV_DIV]; uint16_t len, pos; } fg_ap_t;

typedef struct {
    fg_strip_t st[FG_TRACKS];
    uint8_t fx[FGF_N];
    uint32_t perf;
    uint8_t pk[FGP_NK][2];                /* perillas de cada efecto de performance (bit FGP_*): 64 = como siempre */
    uint32_t dlen, dpos, step, dlen_t;    /* delay: largo en muestras (lo fija el tempo; dlen va hacia dlen_t poco a poco: sin clic) */
    int16_t dl[FG_DLEN], dr[FG_DLEN];
    int32_t dlpl, dlpr;
    int32_t dacc, dpl, dpr, dcl, dcr;     /* delay a media tasa: entrada acumulada, salida anterior y actual */
    uint8_t dph;
    fg_comb_t cl[4], cr[4];
    fg_ap_t al[2], ar[2];
    int32_t racc, rpl, rpr, rcl, rcr;     /* media tasa: entrada acumulada, salida anterior y actual */
    uint8_t rph;
    fg_svf_t fl, fr;                      /* filtro DJ */
    int32_t ff, fq, fmode;                /* coeficiente, 1/Q, -1 pasabajos / 0 nada / 1 pasaaltos */
    int32_t ff_t;                         /* (el coeficiente al que va ff, muestra por muestra) */
    /* el gate con patrones (FX pág. 3): 16 pasos abiertos o cerrados al tempo, en las pistas elegidas, antes del volumen
     * y los envíos (la reverb y el delay oyen lo cortado). Fase en pasos Q24 (módulo 16); el host la amarra al
     * secuenciador cada bloque mientras toca, parado corre sola */
    uint16_t gbits;
    uint8_t gon, gmask;                   /* gon 0: no se toca nada */
    int32_t gshut, gg;                    /* el nivel cerrado (Q15, de PROFUNDIDAD) y la ganancia de ahora */
    uint32_t gph, ginc;
    int32_t comp_env, comp_gain, comp_thr;
    int32_t pump_env;                     /* envolvente del bombo: agacha a las demás */
    uint8_t ksrc;                         /* la pista fuente del SIDECHAIN (0 el bombo; 255 ninguna) */
    uint8_t tdone;                        /* (con pistas elegidas la cinta ya corrió dentro del render)*/
    uint32_t gate_len, gate_pos;          /* GATE: medio dieciseisavo encendido, medio apagado */
    uint32_t crush_cnt; int32_t crush_l, crush_r;
    uint32_t bph, binc;                   /* la fase en dos compases (8 tiempos, Q32) y cuánto avanza por muestra; tocando, el host
                                           * la amarra al secuenciador cada bloque (bsync): BARRIDO, PHASER, GATE, STUTTER y SCATTER
                                           * caen en la rejilla. Parado, corre sola al tempo */
    uint32_t dub_tail;                    /* ECO DUB soltado: muestras que el eco sigue repitiendo */
    uint16_t sbw;                         /* BANDAS: dónde escribe el peine */
    fg_svf_t swl, swr; uint32_t swph; int32_t swf;   /* BARRIDO: el pasabajos que baja y sube */
    fg_svf_t kl, kr; int32_t kamt;        /* SIN BAJOS: el pasabajos que se resta y cuánto (sube y baja en ~3 ms) */
    int32_t apx[2][4], apy[2][4], apfb[2]; uint32_t aph;   /* PHASER: 4 pasatodo por lado y su vaivén */
    uint32_t scl, scp, scb; uint8_t scrv, bsync, fxtr; /* SCATTER: largo del pedazo, dónde va, desde dónde y si va al revés;
                                           * fxtr: las pistas que reciben los FX de performance (bit t; 0xFF todas) */
    uint32_t seed;
    int16_t capl[FG_CAP / 2u], capr[FG_CAP / 2u];   /* cinta: a 22 kHz (el promedio de cada par de muestras) */
    int32_t cpl, cpr;
    uint32_t capw, anchor, loop_len;
    uint64_t rpos;                        /* cabeza de lectura Q32.32 (relativa al ancla) */
    int32_t xf;                           /* mezcla en vivo -> cinta Q15 */
    uint32_t tape_prev;
} fg_mix_t;

void fg_mix_init(fg_mix_t *m);
void fg_mix_strip(fg_mix_t *m, unsigned track, unsigned which, unsigned v);
void fg_mix_mute(fg_mix_t *m, unsigned track, unsigned mute, unsigned solo);
void fg_mix_fx(fg_mix_t *m, unsigned which, unsigned v);
void fg_mix_tempo(fg_mix_t *m, uint32_t step_samples);   /* muestras por dieciseisavo: fija delay y gate */
/* el gate con patrones: patrón 0 (no) / 1..16, PROFUNDIDAD 0..127, pistas (bit t). fg_mix_gate_pos: la fase al empezar
 * el bloque (pasos Q24; FG_GATE_FREE: sigue la suya) y cuánto avanza por muestra */
#define FG_GATE_PATS 16
#define FG_GATE_FREE 0xFFFFFFFFu
extern const uint16_t FG_GATE_PAT[FG_GATE_PATS];
void fg_mix_gate(fg_mix_t *m, unsigned pat, unsigned depth, unsigned mask);
void fg_mix_gate_pos(fg_mix_t *m, uint32_t ph, uint32_t inc);
void fg_mix_perf(fg_mix_t *m, uint32_t flags);
/* las pistas que reciben los FX de performance: las demás van por un bus aparte que se suma después de los efectos.
 * Con todas (0xFF) el sonido es el de siempre, muestra por muestra */
void fg_mix_tracks(fg_mix_t *m, unsigned mask);
void fg_mix_beat(fg_mix_t *m, uint32_t ph, uint32_t inc);   /* la fase en 8 tiempos al empezar el bloque (FG_GATE_FREE: parado, sigue la suya) */
/* in[t]: FG_BLOCK muestras mono por pista; sale estéreo en outl/outr */
void fg_mix_xrev(fg_mix_t *m, unsigned t, int32_t v);
void fg_mix_ksrc(fg_mix_t *m, unsigned t);   /* la fuente del SIDECHAIN (>= FG_TRACKS: ninguna) */
/* las dos perillas de un efecto de performance (bit: el número de bit de FGP_*) */
void fg_mix_perfk(fg_mix_t *m, unsigned bit, unsigned i, unsigned v);   /* envío extra a la reverb que pide el motor de la pista */
void fg_mix_render(fg_mix_t *m, int32_t *const in[FG_TRACKS], int32_t *outl, int32_t *outr, unsigned n);
void fg_mix_tape(fg_mix_t *m, int32_t *outl, int32_t *outr, unsigned n);   /* después de render */
