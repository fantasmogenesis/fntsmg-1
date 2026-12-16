/* Pistas 5..8 · SINTES: ocho motores, cada pista elige uno con ALGORITHM.
 * SH:        NOTA ONDA SUB CORTE | RESO ENV FORMA NIVEL
 *   el SH-101 / S-1: sierra -> cuadrada -> pulso -> PWM, sub −1/−2 oct, filtro 4 polos y una ADSR (FORMA: pluck,
 *   bajo, lead, pad). Bajos de electro, leads, bleeps, stabs.
 * ÁCIDO:     NOTA CORTE RESO ENV | CAÍDA RUGOSIDAD GLIDE NIVEL
 *   sierra o cuadrada (o sync áspero) por un filtro escalera de 24 dB que satura por dentro; acento y glide.
 * FM:        NOTA RAZÓN ÍNDICE FEEDBACK | GOLPE CAÍDA RUGIDO NIVEL
 *   FM de techno: realimentación hasta el caos, salto de altura e índice al golpe, plegado y saturación.
 * CUERDAS:   NOTA DESAFINA BRILLO CORO | ATAQUE SALIDA SUB NIVEL
 *   pad de tres sierras desafinadas y un sub, paso bajo suave y coro: llena la mezcla.
 * Los racks (un motor con sus efectos; las 8 perillas son sus macros):
 * TEXTURA:   NOTA MUESTRA POSICIÓN MOVIMIENTO | BRILLO LAVADO SALIDA NIVEL
 *   texturas hechas afuera y guardadas en la flash (fg_samples), afinadas, onduladas, filtradas, a la reverb.
 * DRON:      NOTA LATIDO FORMA MOVIMIENTO | BRILLO ENSAMBLE SATURA NIVEL
 *   osciladores que laten y derivan despacio, coro y saturación; entra y se va lento.
 * DUB:       NOTA TIPO CORTE CAÍDA | ECO TIEMPO SUCIO NIVEL
 *   stab de acorde con su eco de cinta (uno por máquina: el primer sinte en DUB; los demás, sin eco propio).
 *   TIPO: 8 acordes y DE LA ESCALA (el acorde de la ESCALA de GLO sobre la nota). TOCAR (EDIT pág. 4, fg_synth_toca):
 *   MODO VELOCIDAD PATRÓN INVERSIÓN; MODO e INVERSIÓN también por paso (el lock 7 con FGY_TLK, ver abajo).
 * RESONADOR: NOTA MATERIAL CAÍDA ARCO | BRILLO SIMPATÍA MOVIMIENTO NIVEL
 *   seis modos afinados (cuerda, barra, campana, vidrio) excitados por golpe y arco; simpatía que los sostiene.
 * SAMPLE:    AFINA SAMPLE INICIO CAÍDA | CORTE CRUJIDO MODO NIVEL
 *   el de las 8 pistas (fg_samp.h); AFINA es la nota: las teclas lo tocan cromático. Dos voces.
 * Parafonía: en CUERDAS, TEXTURA y DRON las teclas sostenidas entran a la misma voz (hasta 4 notas por un filtro
 * y una envolvente): suena a acorde grande y cuesta casi lo de una voz.
 * Polifonía: hasta FGY_VOICES notas por pista (el secuenciador y el teclado se enciman; la nota del teclado o del
 * MIDI suena mientras se sostiene). ÁCIDO (glide) sigue en mono con dos ranuras. */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"
#include "fg_samp.h"
#include "fg_adsr.h"

enum { FGY_SH, FGY_ACIDO, FGY_FM, FGY_CUERDAS, FGY_TEXTURA, FGY_DRON, FGY_DUB, FGY_RESONADOR, FGY_SAMPLE, FGY_MODELS };
#define FGY_GRAINS 8
#define FGY_VOICES 4
#define FGY_CHO 256                          /* el coro de CUERDAS y DRON: 5.8 ms de línea por pista */
#define FGY_HOLD 0x7FFFFFFFu                 /* compuerta de una nota sostenida (hasta que se suelte) */
#define FGY_NP 8

typedef struct { uint8_t unused; } fg_synth_shared_t;      /* (antes la foto y el sample: ya no hay) */

typedef struct {
    uint8_t on, model, cnt, accent;
    uint8_t p[FGY_NP];
    uint16_t locked;                     /* parámetros lockeados en este paso: las perillas no los mueven */
    int32_t note_q8, target_q8, gstep;   /* altura (con glide) */
    uint32_t gate;                       /* muestras hasta soltar la nota */
    int32_t amp, att, att_inc, kd, kr, rel;
    int32_t env, ke;                     /* envolvente de modulación (filtro, compuerta, dcw, tensión) Q30 */
    int32_t tens;                        /* SH: el nivel de sostén de su ADSR (Q30) */
    uint32_t ph[3], inc[3], sph;
    int32_t y[4], dc;                    /* filtro escalera */
    fg_svf_t sv;
    int32_t hold;
    uint32_t gpos[FGY_GRAINS], gwinc[FGY_GRAINS], subph;   /* acorde: fases e incrementos de sus 8 osciladores; DRON: su sub */
    int32_t fbz;
    uint8_t key;                         /* la tecla que la sostiene (255: ninguna); para soltarla */
    uint8_t nn, keys[4];                 /* parafonía (pads): las notas sostenidas que suenan en esta voz */
    int32_t nq[4];
    uint32_t age, rng;
    fg_adsr_t ae;                        /* la envolvente de EDIT pág. 3 de esta nota (fg_adsr.h) */
    uint8_t ext;                         /* 1: esa envolvente manda el volumen (el motor se queda arriba); 2: al soltar, la salida del motor */
    union {                              /* (una voz toca un solo modelo: comparten lugar) */
        fg_smpv_t hd[3];                 /* TEXTURA: una cabeza por nota */
        struct { int32_t rz[6][2], rc[6][2]; };   /* RESONADOR: estado y coeficientes de sus modos */
        fg_sampv_t smp;                  /* SAMPLE */
        struct {                         /* DUB: el acorde de esta nota y cómo se toca (TOCAR) */
            int16_t iv[4];               /* semitonos desde la nota, de grave a agudo (iv[3]: el bajo de ACORDE + BAJO) */
            int32_t gn[4];               /* cuánto suena cada nota (Q15; 32768 = entera) */
            uint32_t on[4];              /* RASGUEO: la muestra en que entra cada nota */
            uint32_t fc, nxt, dq8;       /* muestras desde el golpe; el siguiente golpe de la figura; la división (Q8) */
            int32_t pa, pk;              /* ARPEGIO y PULSO: el golpe de cada nota (Q30) y su caída */
            uint16_t pat;                /* PULSO: los 16 pasos */
            uint8_t nv, mode, inv, cur, k, p1, arp, top;
        } dub;
    };
} fgy_voice_t;
#define FGY_ECO 8192                         /* el eco de DUB: 0.74 s a 11 kHz, 8 bits (sucio a propósito) */
typedef struct { int8_t b[FGY_ECO]; uint32_t w, acc, ph; int32_t lp, sum, last, prev; uint8_t sub; } fgy_eco_t;

typedef struct {
    uint8_t model, cur;
    uint8_t p[FGY_MODELS][FGY_NP];
    fgy_voice_t v[FGY_VOICES];
    int16_t cho[FGY_CHO];                /* coro / vibrato de la pista */
    uint32_t chw, chph;
    const fg_synth_shared_t *sh;
    int32_t last_q8;
    int32_t peak;
    uint8_t maxv;                        /* voces permitidas ahora (la plataforma baja a 2 si el núcleo no da) */
    uint32_t age;
    uint32_t step;                       /* muestras por dieciseisavo (el eco de DUB va a tempo) */
    fgy_eco_t *eco;                      /* el eco de DUB, si esta pista lo tiene (lo da la plataforma) */
    int32_t xrev;                        /* TEXTURA: cuánto pide de reverb su LAVADO (Q15; la mezcla lo suma al envío) */
    const fg_adsr_k_t *env;              /* EDIT pág. 3 de la pista (la da la plataforma; 0 o neutra: no se toca) */
    uint8_t toca[4];                     /* DUB, TOCAR: MODO (FGY_T_*), VELOCIDAD 0..127, PATRÓN 0..11, INVERSIÓN (FGY_I_*) */
    uint8_t scale, alt;                  /* la ESCALA de GLO (DE LA ESCALA); RASGUEO ALTERNADO: hacia dónde va el que sigue */
    int8_t root;                         /* la tónica de GLO (0 = C) */
    int16_t lastch[3];                   /* el último acorde de la pista (notas Q8), para INVERSIÓN AUTO; 0: ninguno */
} fg_synth_t;
/* TOCAR */
enum { FGY_T_BLOQUE, FGY_T_ARRIBA, FGY_T_ABAJO, FGY_T_ALTERNADO, FGY_T_ARPEGIO, FGY_T_PULSO, FGY_T_BAJO, FGY_T_N };
enum { FGY_I_FUND, FGY_I_PRIMERA, FGY_I_SEGUNDA, FGY_I_ABIERTO, FGY_I_AUTO, FGY_I_N };
#define FGY_DUB_TIPOS 9                      /* TIPO: 8 acordes y DE LA ESCALA (la última) */
#define FGY_PULSOS 12
#define FGY_ARPS 4                           /* SUBE, BAJA, SUBE Y BAJA, AZAR */
extern const uint16_t FGY_PULSO[FGY_PULSOS];
/* MODO e INVERSIÓN por paso: el lock 7 de DUB (el de NIVEL, que ninguna perilla lockea) con el bit alto prendido:
 * FGY_TLK | MODO << 3 | INVERSIÓN; 7 en cualquiera de los dos = ese no está lockeado */
#define FGY_TLK 0x80u
#define FGY_TLK_M(v) (((v) >> 3) & 7u)
#define FGY_TLK_I(v) ((v) & 7u)
void fg_synth_toca(fg_synth_t *s, const uint8_t t[4]);
void fg_synth_scale(fg_synth_t *s, unsigned scale, int root);
unsigned fg_synth_dub_tipo(unsigned v);       /* TIPO (0..127) -> 0..8 (8: DE LA ESCALA) */
unsigned fg_synth_dub_tipo_v11(unsigned v);   /* un TIPO guardado hasta la v11 (8 acordes) al de ahora: el mismo acorde */

void fg_synth_init(fg_synth_t *s, const fg_synth_shared_t *sh, unsigned model);
void fg_synth_param(fg_synth_t *s, unsigned model, unsigned i, unsigned v);
void fg_synth_model(fg_synth_t *s, unsigned model);
/* key: la tecla que la sostiene (gate = FGY_HOLD hasta fg_synth_release), 255 = nota del secuenciador */
void fg_synth_trig(fg_synth_t *s, unsigned vel, const uint8_t *ov, unsigned mask, uint32_t gate, unsigned key);
void fg_synth_release(fg_synth_t *s, unsigned key);
/* que no suenen más de n voces: las más viejas que sobren se apagan rápido (no esperan su SALIDA) */
void fg_synth_limit(fg_synth_t *s, unsigned n);
unsigned fg_synth_voices(const fg_synth_t *s);
void fg_synth_render(fg_synth_t *s, int32_t *out, unsigned n);
