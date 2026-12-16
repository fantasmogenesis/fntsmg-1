#include "fg_mix.h"

static const uint16_t COMB[4] = {1116, 1188, 1277, 1356}, AP[2] = {556, 441};
/* DELAY TIEMPO: 8 divisiones, en medios dieciseisavos: 1/32 1/16 3/32 1/8 3/16 1/4 3/8 1/2 */
static const uint8_t DIV[8] = {1, 2, 3, 4, 6, 8, 12, 16};
/* SIN AGUDOS: su pasabajos, cuánto entra (sube y baja en ~3 ms) y sus dos perillas (en RAM: la mezcladora va en el pool) */
static fg_svf_t hc_l, hc_r;
static int32_t hc_amt;
static uint8_t hc_pk[2] = {64, 64};

void fg_mix_init(fg_mix_t *m)
{
    fg_zero(m, sizeof *m);
    m->fxtr = 0xFF;
    hc_pk[0] = hc_pk[1] = 64; hc_amt = 0; fg_zero(&hc_l, sizeof hc_l); fg_zero(&hc_r, sizeof hc_r);
    for (int t = 0; t < FG_TRACKS; t++) { m->st[t].v[FGX_VOL] = 100; m->st[t].v[FGX_PAN] = 64; m->st[t].v[FGX_FILT] = 64; m->st[t].v[FGX_DUCK] = 64; }
    for (int c = 0; c < 4; c++) { m->cl[c].len = COMB[c] / FG_REV_DIV; m->cr[c].len = (uint16_t)((COMB[c] + 23u) / FG_REV_DIV); }
    for (int a = 0; a < 2; a++) { m->al[a].len = AP[a] / FG_REV_DIV; m->ar[a].len = (uint16_t)((AP[a] + 23u) / FG_REV_DIV); }
    static const uint8_t FX0[FGF_N] = {4, 50, 70, 70, 60, 64, 0, 30};
    for (int i = 0; i < FGF_N; i++) m->fx[i] = FX0[i];
    m->comp_gain = 4096;
    for (int i = 0; i < FGP_NK; i++) m->pk[i][0] = m->pk[i][1] = 64;
    m->seed = 0xfacade1u;
    fg_mix_tempo(m, 5337);
}

void fg_mix_xrev(fg_mix_t *m, unsigned t, int32_t v) { if (t < FG_TRACKS) m->st[t].xrev = v; }
void fg_mix_ksrc(fg_mix_t *m, unsigned t) { if (t != m->ksrc) m->pump_env = 0; m->ksrc = (uint8_t)(t < FG_TRACKS ? t : 255u); }

/* los 16 patrones del gate: bit k = paso k, 1 abierto */
#define GP(s) ((s)[0] == 'x' ? 1u : 0u) | ((s)[1] == 'x' ? 2u : 0u) | ((s)[2] == 'x' ? 4u : 0u) | ((s)[3] == 'x' ? 8u : 0u) | \
              ((s)[4] == 'x' ? 16u : 0u) | ((s)[5] == 'x' ? 32u : 0u) | ((s)[6] == 'x' ? 64u : 0u) | ((s)[7] == 'x' ? 128u : 0u) | \
              ((s)[8] == 'x' ? 256u : 0u) | ((s)[9] == 'x' ? 512u : 0u) | ((s)[10] == 'x' ? 1024u : 0u) | ((s)[11] == 'x' ? 2048u : 0u) | \
              ((s)[12] == 'x' ? 4096u : 0u) | ((s)[13] == 'x' ? 8192u : 0u) | ((s)[14] == 'x' ? 16384u : 0u) | ((s)[15] == 'x' ? 32768u : 0u)
const uint16_t FG_GATE_PAT[FG_GATE_PATS] = {
    GP("x.x.x.x.x.x.x.x."), GP("xx..xx..xx..xx.."), GP("x...x...x...x..."), GP(".x.x.x.x.x.x.x.x"),
    GP("xxx.xxx.xxx.xxx."), GP("x..x..x..x..x..."), GP("x..x..x...x..x.."), GP("x.xx.xx.x.xx.xx."),
    GP("xxxxxxxx........"), GP("x.x..x.x..x.x..."), GP("xx.x.xx.xx.x.xx."), GP("x...x.x...x.x.x."),
    GP("xxxx.x.xxxxx.x.x"), GP("xx.xx.x.xx.xx.x."), GP("x.xxx.x.x.xxx.x."), GP("x.......x.x.x.xx"),
};
#undef GP
void fg_mix_gate(fg_mix_t *m, unsigned pat, unsigned depth, unsigned mask)
{
    unsigned was = m->gon;
    m->gon = (uint8_t)(pat >= 1u && pat <= FG_GATE_PATS && mask);
    m->gbits = m->gon ? FG_GATE_PAT[pat - 1u] : 0xFFFFu;
    m->gmask = (uint8_t)mask;
    m->gshut = 32767 - (int32_t)(depth > 127u ? 127u : depth) * 32767 / 127;
    if (!was) m->gg = 32767;                                   /* (se prende abierto: el primer paso cerrado baja con su rampa) */
}
void fg_mix_gate_pos(fg_mix_t *m, uint32_t ph, uint32_t inc) { if (ph != FG_GATE_FREE) m->gph = ph % (16u << 24); m->ginc = inc; }
/* la ganancia del gate en cada muestra (Q15). Cambia a lo más (abierto − cerrado)/128 por muestra (~3 ms): la rampa que
 * cierra termina justo en la orilla del paso, la que abre empieza en ella */
static void gate_gains(fg_mix_t *m, int32_t *gg, unsigned n)
{
    uint32_t ph = m->gph, inc = m->ginc, top = 16u << 24;
    int32_t g = m->gg, shut = m->gshut, slope = (32767 - shut) >> 7;
    uint64_t look = (uint64_t)inc * 128u;
    if (slope < 1) slope = 1;
    for (unsigned i = 0; i < n; i++) {
        unsigned st = ph >> 24, bit = (m->gbits >> st) & 1u, nb = (m->gbits >> ((st + 1u) & 15u)) & 1u;
        int32_t tgt = bit ? 32767 : shut;
        if (bit && !nb && (uint64_t)(((st + 1u) << 24) - ph) <= look) tgt = shut;
        int32_t d = tgt - g;
        g += d > slope ? slope : d < -slope ? -slope : d;
        gg[i] = g;
        ph += inc; if (ph >= top) ph -= top;
    }
    m->gph = ph; m->gg = g;
}
void fg_mix_perfk(fg_mix_t *m, unsigned bit, unsigned i, unsigned v)
{
    if (bit < FGP_NK && i < 2u) m->pk[bit][i] = (uint8_t)(v > 127u ? 127u : v);
    if (bit == 12u && i < 2u) hc_pk[i] = (uint8_t)(v > 127u ? 127u : v);   /* (SIN AGUDOS) */
    if (bit == 1u) m->gate_len = m->step * (m->pk[1][0] < 43u ? 2u : m->pk[1][0] < 86u ? 1u : 0u) + (m->pk[1][0] >= 86u ? m->step / 2u : 0u);   /* (GATE) */
}
void fg_mix_strip(fg_mix_t *m, unsigned t, unsigned which, unsigned v)
{
    if (t >= FG_TRACKS || which >= FGX_STRIP) return;
    fg_strip_t *s = &m->st[t];
    s->v[which] = (uint8_t)(v > 127u ? 127u : v);
    if (which == FGX_FILT) {
        /* abajo de 64 deja los graves (de 16 kHz a 88 Hz), arriba los agudos (de 20 Hz a 8 kHz). Las octavas no van parejas
         * por la perilla: van como (2x + 3x²)/5 (x = qué tan lejos del centro), así el primer tramo se mueve fino (la mitad
         * de octava por clic que antes) y el último más rápido. Antes, en agudos, de 10 a 16 pasaba de 50 a 90 Hz en
         * octavas iguales: ahí viven el bombo y el bajo y se oía como un brinco */
        unsigned f = s->v[FGX_FILT], d = f < 64u ? 64u - f : f - 64u, dm = f < 64u ? 64u : 63u;
        uint32_t x = d * 65536u / dm, c = (2u * x + 3u * (uint32_t)(((uint64_t)x * x) >> 16)) / 5u;   /* Q16 */
        uint32_t hz = f < 64u ? (16000u << 16) / fg_exp2_q16(c * 15u >> 1)   /* 7.5 oct */
                              : (uint32_t)(((uint64_t)20u * fg_exp2_q16(c * 173u / 20u)) >> 16);   /* 8.65 oct */
        if (hz > 15000u) hz = 15000u;
        unsigned sd = f < 64u ? 1u : f > 64u ? 2u : 0u;
        s->ff_t = fg_svf2_f(hz);
        s->fq = 30000;                                      /* (un poco de resonancia fija: la perilla es ANCHO) */
        if (!s->ff || sd != s->fside) {                     /* se prende o cruza el centro: ahí los dos lados casi no filtran */
            s->ff = s->ff_t;
            if (!s->fside) s->sv.lo = s->sv.bp = s->sv.hi = 0;
        }
        s->fside = (uint8_t)sd;
    }
}
void fg_mix_mute(fg_mix_t *m, unsigned t, unsigned mute, unsigned solo)
{
    if (t < FG_TRACKS) { m->st[t].mute = (uint8_t)mute; m->st[t].solo = (uint8_t)solo; }
}
void fg_mix_fx(fg_mix_t *m, unsigned which, unsigned v)
{
    if (which >= FGF_N) return;
    m->fx[which] = (uint8_t)(v > 127u ? 127u : v);
    if (which == FGF_DTIME) fg_mix_tempo(m, m->step);
}
void fg_mix_tempo(fg_mix_t *m, uint32_t step)
{
    m->step = step;
    uint32_t d = step * DIV[m->fx[FGF_DTIME] * 8u / 128u] / 2u;
    uint32_t top = (FG_DLEN - 1u) << FG_DLY_HALF;               /* (dlen sigue en muestras de 44 kHz) */
    m->dlen_t = d >= top ? top : d < 16u ? 16u : d;
    if (!m->dlen) m->dlen = m->dlen_t;                          /* (al empezar, de una vez; luego se desliza como cinta) */
    m->gate_len = step;
    fg_mix_perfk(m, 1, 0, m->pk[1][0]);
}
void fg_mix_perf(fg_mix_t *m, uint32_t flags)
{
    uint32_t up = flags & ~m->perf, down = m->perf & ~flags;
    if (up & FGP_SWEEP) { m->swph = 0; fg_zero(&m->swl, sizeof m->swl); fg_zero(&m->swr, sizeof m->swr); }
    if (up & FGP_PHASER) { fg_zero(m->apx, sizeof m->apx); fg_zero(m->apy, sizeof m->apy); m->apfb[0] = m->apfb[1] = 0; m->aph = 0; }
    if (down & FGP_DUB) m->dub_tail = m->step * 16u;            /* ECO DUB suelto: el eco sigue un compás y se apaga */
    if (up & FGP_DUB) m->dub_tail = 0;
    m->perf = flags;
}
/* BANDAS (como el SBF de la SP-404): un peine con realimentación deja pasar armónicos de 1/retardo; va en RAM, no en
 * el pool (la mezcladora vive en el pool, que va justo) */
#define FG_SBF_N 256u
/* las pistas que no reciben los FX de performance (fxtr): su suma, que entra después de los efectos (RAM, no pool) */
static int32_t dry_l[FG_BLOCK], dry_r[FG_BLOCK];
static int16_t sbf_l[FG_SBF_N], sbf_r[FG_SBF_N];
void fg_mix_tracks(fg_mix_t *m, unsigned mask) { m->fxtr = (uint8_t)mask; }
void fg_mix_beat(fg_mix_t *m, uint32_t ph, uint32_t inc) { m->bsync = ph != FG_GATE_FREE; if (m->bsync) m->bph = ph; m->binc = inc; }
/* muestras que faltan para la siguiente línea de una rejilla de `per` divisiones por tiempo, cada una de `g` muestras */
static uint32_t grid_rem(uint32_t bph, unsigned per, uint32_t g) { return (uint32_t)(((uint64_t)(0u - bph * 8u * per) * g) >> 32); }

static int32_t comb(fg_comb_t *c, int32_t x, int32_t fb, int32_t damp)
{
    int32_t y = c->buf[c->pos];
    c->lp = y + fg_mul15(c->lp - y, damp);
    c->buf[c->pos] = (int16_t)fg_clamp16(x + fg_mul15(c->lp, fb));
    if (++c->pos >= c->len) c->pos = 0;
    return y;
}
static int32_t allpass(fg_ap_t *a, int32_t x)
{
    int32_t b = a->buf[a->pos];
    a->buf[a->pos] = (int16_t)fg_clamp16(x + (b >> 1));
    if (++a->pos >= a->len) a->pos = 0;
    return b - x;
}

/* filtro DJ: 64 nada; abajo pasabajos de 18 kHz a 140 Hz; arriba pasaaltos de 20 Hz a 5 kHz */
static void dj_coef(fg_mix_t *m)
{
    int32_t v = m->fx[FGF_FILT], q = 23000;
    if (v > 60 && v < 68) { m->fmode = 0; return; }
    uint32_t fc;
    int32_t mode = v <= 60 ? -1 : 1;
    if (v <= 60) fc = (uint32_t)(((uint64_t)140u * fg_exp2_q16((uint32_t)(v * 7 * 65536 / 60))) >> 16);
    else fc = (uint32_t)(((uint64_t)20u * fg_exp2_q16((uint32_t)((v - 68) * 8 * 65536 / 59))) >> 16);
    m->ff_t = fg_svf2_f(fc > 15000u ? 15000u : fc);
    if (mode != m->fmode) {                                     /* se prende o cambia de lado: de una vez y desde cero */
        if (!m->fmode) { fg_zero(&m->fl, sizeof m->fl); fg_zero(&m->fr, sizeof m->fr); }
        m->ff = m->ff_t;
    }
    m->fmode = mode;                                            /* (luego ff va hacia ff_t muestra por muestra) */
    m->fq = q < 3000 ? 3000 : q;
}

/* el filtro DJ y el drive del bus, y BITS y GATE de performance (una muestra) */
static inline void dj_drive(fg_mix_t *m, int32_t *pl, int32_t *pr, int32_t drive)
{
    int32_t l = *pl, r = *pr;
    if (m->fmode) {
        if (m->ff != m->ff_t) { int32_t dd = (m->ff_t - m->ff) >> 8; m->ff += dd ? dd : m->ff_t > m->ff ? 1 : -1; }
        fg_svf2(&m->fl, l, m->ff, m->fq); fg_svf2(&m->fr, r, m->ff, m->fq);
        l = m->fmode < 0 ? m->fl.lo : m->fl.hi; r = m->fmode < 0 ? m->fr.lo : m->fr.hi;
    }
    if (m->fx[FGF_DRIVE]) {
        l = fg_soft((int32_t)(((int64_t)l * drive) >> 12)); r = fg_soft((int32_t)(((int64_t)r * drive) >> 12));
    }
    *pl = l; *pr = r;
}
static inline void bits_gate(fg_mix_t *m, int32_t *pl, int32_t *pr)
{
    int32_t l = *pl, r = *pr;
    if (m->perf & FGP_BITS) {
        unsigned rate = 1u + m->pk[0][1] * 10u / 127u, bits = 6u + m->pk[0][0] * 8u / 127u;   /* K1 cuántos bits se van, K2 tasa */
        int32_t keep = ~(int32_t)((1u << bits) - 1u);
        if (m->crush_cnt++ % rate == 0) { m->crush_l = l & keep; m->crush_r = r & keep; }
        l = m->crush_l; r = m->crush_r;
    }
    if (m->perf & FGP_GATE) {
        if (++m->gate_pos >= m->gate_len) m->gate_pos = 0;
        unsigned w = m->pk[1][1] < 16u ? 16u : m->pk[1][1] > 112u ? 112u : m->pk[1][1];   /* K2: cuánto suena (64 = la mitad) */
        if (m->gate_pos >= (uint32_t)(((uint64_t)m->gate_len * w) >> 7)) { l = 0; r = 0; }
    }
    *pl = l; *pr = r;
}

void fg_mix_render(fg_mix_t *m, int32_t *const in[FG_TRACKS], int32_t *outl, int32_t *outr, unsigned n)
{
    int32_t L[FG_BLOCK], R[FG_BLOCK], ds[FG_BLOCK], rs[FG_BLOCK];
    fg_zero(L, n * 4u); fg_zero(R, n * 4u); fg_zero(ds, n * 4u); fg_zero(rs, n * 4u);
    unsigned any_solo = 0;
    for (int t = 0; t < FG_TRACKS; t++) any_solo |= m->st[t].solo;
    /* el bombo manda: las demás pistas van 3 dB abajo y su golpe las agacha ~4 dB (ataque inmediato, regreso ~120 ms).
     * El bombo es la pista fuente del SIDECHAIN (GLO pág. 4; sin fuente nadie agacha y la que va arriba es la 1) */
    int32_t duck[FG_BLOCK], gg[FG_BLOCK];
    if (m->gon) gate_gains(m, gg, n);
    unsigned ks = m->ksrc < FG_TRACKS ? m->ksrc : 0u, pump = m->ksrc < FG_TRACKS && !(m->st[ks].mute || (any_solo && !m->st[ks].solo));
    if (pump) {
        int32_t e = m->pump_env;
        for (unsigned i = 0; i < n; i++) {
            int32_t a = in[ks][i] < 0 ? -in[ks][i] : in[ks][i];
            if (a > e) e = a; else e -= (e >> 12) + 1;
            if (e < 0) e = 0;
            int32_t d = e * 3; if (d > 32767) d = 32767;
            duck[i] = d;
        }
        m->pump_env = e;
    }

    /* pistas: volumen sin saltos, paneo de potencia constante, envíos posfader */
    unsigned part = m->fxtr != 0xFFu;                  /* pistas elegidas: las demás, al bus aparte (y la cinta solo graba las elegidas) */
    if (part) { fg_zero(dry_l, n * 4u); fg_zero(dry_r, n * 4u); }
    for (int t = 0; t < FG_TRACKS; t++) {
        fg_strip_t *s = &m->st[t];
        int32_t target = fg_amount(s->v[FGX_VOL], 32767), mtarget = (s->mute || (any_solo && !s->solo)) ? 0 : 32767;
        int32_t g = s->gain, step = (target - g) / (int32_t)n, mg = s->mgain, mstep = (mtarget - mg) / (int32_t)n;
        uint32_t th = (uint32_t)s->v[FGX_PAN] * (0x40000000u / 127u);
        int32_t gl = fg_sin(th + 0x40000000u), gr = fg_sin(th);
        int32_t sd = fg_amount(s->v[FGX_DLY], 32767), sr = fg_amount(s->v[FGX_REV], 32767) + s->xrev, pk = 0;
        if (sr > 32767) sr = 32767;
        unsigned wid = s->v[FGX_WIDTH], wdel = 20u + wid * 7u / 4u;   /* ANCHO: 0.5 .. 5.5 ms al otro lado */
        int32_t wg = (int32_t)wid * 200;
        unsigned filt = s->v[FGX_FILT] != 64u && s->ff, sat = s->v[FGX_SAT], gate = m->gon && ((m->gmask >> t) & 1u);
        unsigned wet = !part || ((m->fxtr >> t) & 1u);
        unsigned dub = wet && (m->perf & FGP_DUB) != 0, revw = wet && (m->perf & FGP_REVW) != 0;   /* ECO DUB: todo entra al eco; REVERB: a la reverb */
        int32_t *SL = wet ? L : dry_l, *SR = wet ? R : dry_r;
        int32_t ff = s->ff, fft = s->ff_t;
        int32_t drive = 4096 + (int32_t)sat * 150, dk = (int32_t)s->v[FGX_DUCK] * 195;   /* SIDECHAIN 64 = los ~4 dB de siempre */
        int32_t *x = in[t];
        unsigned mfull = mg == 32767 && mtarget == 32767;   /* sonando: la pista pasa intacta */
        for (unsigned i = 0; i < n; i++) {
            g += step; mg += mstep;
            int32_t y = mfull ? x[i] : (x[i] = fg_mul15(x[i], mg));   /* la pista callada también sale callada por USB */
            if (filt) {
                if (ff != fft) { int32_t dd = (fft - ff) >> 8; ff += dd ? dd : fft > ff ? 1 : -1; }
                fg_svf2(&s->sv, y, ff, s->fq); y = s->v[FGX_FILT] < 64u ? s->sv.lo : s->sv.hi;
            }
            if (sat) y = fg_soft((int32_t)(((int64_t)y * drive) >> 12));
            if (filt | sat) x[i] = y;                       /* por USB (8 pistas) la pista sale con su FILTRO y su SAT */
            if (gate) y = fg_mul15(y, gg[i]);
            y = fg_mul15(y, g);
            if ((unsigned)t != ks) y = fg_mul15(pump && dk ? y - fg_mul15(y, fg_mul15(duck[i], dk)) : y, 23170);
            if (wid) {                                          /* el lado que se retrasa se abre, el otro se queda */
                s->wd[s->ww & (FGX_WD - 1u)] = (int16_t)fg_clamp16(y);
                int32_t dly = s->wd[(uint8_t)(s->ww - wdel)];
                s->ww++;
                SL[i] += fg_mul15(y, gl); SR[i] += fg_mul15(y - fg_mul15(y, wg) + fg_mul15(dly, wg), gr);
            } else { SL[i] += fg_mul15(y, gl); SR[i] += fg_mul15(y, gr); }
            if (dub) ds[i] += y;
            else if (sd) ds[i] += fg_mul15(y, sd);
            if (revw) rs[i] += y;
            else if (sr) rs[i] += fg_mul15(y, sr);
            int32_t a = y < 0 ? -y : y; if (a > pk) pk = a;
        }
        s->gain = target; s->mgain = mtarget; s->peak = pk; s->ff = ff;
    }

    /* delay ping-pong sincronizado al tempo */
    int32_t fb = (int32_t)m->fx[FGF_DFB] * 245, tone = 30000 - (int32_t)m->fx[FGF_DTONE] * 220;
    if ((m->perf & FGP_DUB) || m->dub_tail) {                   /* ECO DUB: K1 cuánto se repite, K2 el tono (64: oscuro, de cinta) */
        int32_t fd = 22000 + (int32_t)m->pk[2][0] * 70; if (fd > 30500) fd = 30500;
        if (fd > fb) fb = fd;
        tone = 31000 - (int32_t)m->pk[2][1] * 200;
        m->dub_tail = m->dub_tail > n ? m->dub_tail - n : 0;
    }
    /* reverb: 4 peines + 2 pasatodo por lado */
    int32_t rfb = 22937 + (int32_t)m->fx[FGF_RSIZE] * 72, damp = 26000 - (int32_t)m->fx[FGF_RTONE] * 180;
    if (m->perf & FGP_REVW) {                                   /* REVERB: K1 la cola (64: muy larga), K2 el tono */
        rfb = 30600 + (int32_t)m->pk[4][0] * 13;
        damp = 30000 - (int32_t)m->pk[4][1] * 190;
    }
    if (FG_REV_HALF) damp = fg_mul15(damp, damp);               /* el mismo corte con la mitad de pasos */
    int32_t dla = 32767 - tone;                                 /* tono del delay: a media tasa, 1 - (1 - a)^2 */
    if (FG_DLY_HALF) dla = 2 * dla - fg_mul15(dla, dla);
    (void)dla;
    dj_coef(m);
    for (unsigned i = 0; i < n; i++) {
        int32_t din = ds[i];
#if FG_DLY_HALF
        /* un paso cada dos muestras con el promedio de las dos, la salida interpola (como la reverb) */
        int32_t yl, yr;
        m->dacc += din;
        if (m->dph) {
            if (m->dlen != m->dlen_t) m->dlen += m->dlen < m->dlen_t ? 1u : (uint32_t)-1;   /* otro tempo: el largo se desliza (1 por paso) */
            uint32_t rp = (m->dpos - (m->dlen >> 1)) & (FG_DLEN - 1u);
            int32_t sl = m->dl[rp], sr = m->dr[rp];
            m->dlpl += fg_mul15(sl - m->dlpl, dla); m->dlpr += fg_mul15(sr - m->dlpr, dla);
            m->dl[m->dpos] = (int16_t)fg_clamp16((m->dacc >> 1) + fg_mul15(m->dlpr, fb));
            m->dr[m->dpos] = (int16_t)fg_clamp16(fg_mul15(m->dlpl, fb));
            m->dpos = (m->dpos + 1u) & (FG_DLEN - 1u);
            m->dacc = 0;
            m->dpl = m->dcl; m->dpr = m->dcr; m->dcl = sl; m->dcr = sr;
            yl = m->dpl; yr = m->dpr;
        } else {
            yl = (m->dpl + m->dcl) >> 1; yr = (m->dpr + m->dcr) >> 1;
        }
        m->dph ^= 1u;
#else
        if (m->dlen != m->dlen_t) m->dlen += m->dlen < m->dlen_t ? 1u : (uint32_t)-1;
        uint32_t rp = (m->dpos - m->dlen) & (FG_DLEN - 1u);
        int32_t yl = m->dl[rp], yr = m->dr[rp];
        m->dlpl += fg_mul15(yl - m->dlpl, 32767 - tone); m->dlpr += fg_mul15(yr - m->dlpr, 32767 - tone);
        m->dl[m->dpos] = (int16_t)fg_clamp16(din + fg_mul15(m->dlpr, fb));
        m->dr[m->dpos] = (int16_t)fg_clamp16(fg_mul15(m->dlpl, fb));
        m->dpos = (m->dpos + 1u) & (FG_DLEN - 1u);
#endif
        int32_t rin = rs[i] >> 3, wl = 0, wr = 0;
#if FG_REV_HALF
        /* un paso de reverb cada dos muestras con el promedio de las dos; la salida interpola entre los dos
         * últimos pasos (1.5 muestras de retraso) */
        m->racc += rin;
        if (m->rph) {
            int32_t x = m->racc >> 1;
            m->racc = 0;
            for (int c = 0; c < 4; c++) { wl += comb(&m->cl[c], x, rfb, damp); wr += comb(&m->cr[c], x, rfb, damp); }
            for (int a = 0; a < 2; a++) { wl = allpass(&m->al[a], wl); wr = allpass(&m->ar[a], wr); }
            m->rpl = m->rcl; m->rpr = m->rcr; m->rcl = wl; m->rcr = wr;
            wl = m->rpl; wr = m->rpr;
        } else {
            wl = (m->rpl + m->rcl) >> 1; wr = (m->rpr + m->rcr) >> 1;
        }
        m->rph ^= 1u;
#else
        for (int c = 0; c < 4; c++) { wl += comb(&m->cl[c], rin, rfb, damp); wr += comb(&m->cr[c], rin, rfb, damp); }
        for (int a = 0; a < 2; a++) { wl = allpass(&m->al[a], wl); wr = allpass(&m->ar[a], wr); }
#endif
        if (part) { dry_l[i] += yl + (wl >> 1); dry_r[i] += yr + (wr >> 1); }   /* (las colas del delay y la reverb pasan tal cual) */
        else { L[i] += yl + (wl >> 1); R[i] += yr + (wr >> 1); }
    }

    /* bus maestro: filtro DJ, drive, los de performance, bits, gate, compresor, limitador */
    int32_t drive = 4096 + (int32_t)m->fx[FGF_DRIVE] * 160;
    int32_t pk = 0;
    uint32_t pf = m->perf, b8 = m->binc ? m->binc : m->step ? 0xFFFFFFFFu / (32u * m->step) : 0u, binc = b8 << 3;   /* (por tiempo) */
    /* BANDAS: K1 la separación (de 220 Hz a 4.4 kHz), K2 qué tan angostas */
    uint32_t sd = 200u - m->pk[3][0] * 3u / 2u;
    int32_t sg = 16000 + (int32_t)m->pk[3][1] * 120, sn = (32767 - sg) * 2;
    /* BARRIDO: un pasabajos que baja y sube en 2, 4 u 8 tiempos (K1); K2 la resonancia */
    uint32_t swinc = binc / (m->pk[5][0] < 43u ? 2u : m->pk[5][0] < 86u ? 4u : 8u);
    if (m->bsync && (pf & FGP_SWEEP)) m->swph = m->bph * (m->pk[5][0] < 43u ? 4u : m->pk[5][0] < 86u ? 2u : 1u);   /* (tocando: abierto en el 1) */
    int32_t swq = 30000 - (int32_t)m->pk[5][1] * 210; if (swq < 3000) swq = 3000;
    /* SIN BAJOS: K1 hasta dónde (de 80 a 840 Hz; 64: ~460 Hz), K2 cuánto se quitan (64: ~−10 dB; 127: todo) */
    int32_t kf = fg_svf2_f(80u + m->pk[9][0] * 6u), kt = (pf & FGP_LOCUT) ? 16384 + (int32_t)m->pk[9][1] * 129 : 0;
    /* PHASER: K1 la velocidad (4, 2 o 1 tiempo por vuelta), K2 la profundidad */
    uint32_t apinc = m->pk[10][0] < 43u ? binc / 4u : m->pk[10][0] < 86u ? binc / 2u : binc;
    if (m->bsync && (pf & FGP_PHASER)) m->aph = m->bph * (m->pk[10][0] < 43u ? 2u : m->pk[10][0] < 86u ? 4u : 8u);
    if (m->bsync && (pf & FGP_GATE) && m->gate_len) {          /* GATE: abre en cada octavo, dieciseisavo o treintaidosavo */
        uint32_t f = m->bph * (m->pk[1][0] < 43u ? 16u : m->pk[1][0] < 86u ? 32u : 64u);
        m->gate_pos = (uint32_t)(((uint64_t)f * m->gate_len) >> 32);
        m->gate_pos = m->gate_pos ? m->gate_pos - 1u : m->gate_len - 1u;   /* (el ++ de la primera muestra lo deja en su lugar) */
    }
    int32_t apk = (int32_t)m->pk[10][1] * 180;
    /* SIN AGUDOS: K1 hasta dónde (de 120 Hz a 7.6 kHz; 64: ~1 kHz), K2 la resonancia (como el BARRIDO) */
    int32_t ht = (pf & FGP_HICUT) ? 32767 : 0, hf = fg_svf2_f((uint32_t)((120u * fg_exp2_q16((uint32_t)hc_pk[0] * 3096u)) >> 16));
    int32_t hq = 30000 - (int32_t)hc_pk[1] * 210; if (hq < 3000) hq = 3000;
    for (unsigned i = 0; i < n; i++) {
        int32_t l = L[i], r = R[i];
        if (pf & FGP_SBF) {
            uint16_t w = m->sbw, rp = (uint16_t)((w - sd) & (FG_SBF_N - 1u));
            int32_t yl = l + fg_mul15(sbf_l[rp], sg), yr = r + fg_mul15(sbf_r[rp], sg);
            sbf_l[w] = (int16_t)fg_clamp16(yl); sbf_r[w] = (int16_t)fg_clamp16(yr);
            m->sbw = (uint16_t)((w + 1u) & (FG_SBF_N - 1u));
            l = fg_mul15(yl, sn); r = fg_mul15(yr, sn);
        }
        if (pf & FGP_SWEEP) {
            if ((i & 15u) == 0) {
                uint32_t x = m->swph >> 16, t = x < 32768u ? 65535u - 2u * x : 2u * x - 65536u;   /* abierto, cerrado, abierto */
                m->swf = fg_svf2_f((uint32_t)((120u * fg_exp2_q16(t * 6u)) >> 16));   /* de 7.7 kHz a 120 Hz */
            }
            m->swph += swinc;
            fg_svf2(&m->swl, l, m->swf, swq); fg_svf2(&m->swr, r, m->swf, swq);
            l = m->swl.lo; r = m->swr.lo;
        }
        if (kt || m->kamt) {
            int32_t d = kt - m->kamt;
            m->kamt += d > 64 || d < -64 ? d >> 6 : d;
            fg_svf2(&m->kl, l, kf, 23000); fg_svf2(&m->kr, r, kf, 23000);
            l -= fg_mul15(m->kl.lo, m->kamt); r -= fg_mul15(m->kr.lo, m->kamt);
            if (!m->kamt) { fg_zero(&m->kl, sizeof m->kl); fg_zero(&m->kr, sizeof m->kr); }
        }
        if (ht || hc_amt) {
            int32_t d = ht - hc_amt;
            hc_amt += d > 64 || d < -64 ? d >> 6 : d;
            fg_svf2(&hc_l, l, hf, hq); fg_svf2(&hc_r, r, hf, hq);
            l -= fg_mul15(l - hc_l.lo, hc_amt); r -= fg_mul15(r - hc_r.lo, hc_amt);
            if (!hc_amt) { fg_zero(&hc_l, sizeof hc_l); fg_zero(&hc_r, sizeof hc_r); }
        }
        if (pf & FGP_PHASER) {
            for (unsigned c = 0; c < 2u; c++) {
                int32_t lfo = fg_sin(m->aph + (c ? 0x40000000u : 0u));
                int32_t a = 8000 + (int32_t)((((uint32_t)(lfo + 32768)) * 22000u) >> 16);
                int32_t x = (c ? r : l) + fg_mul15(m->apfb[c], apk);
                for (unsigned k = 0; k < 4u; k++) {
                    int32_t y = fg_mul15(a, m->apy[c][k] - x) + m->apx[c][k];
                    m->apx[c][k] = x; m->apy[c][k] = y; x = y;
                }
                m->apfb[c] = x;
                if (c) r = (r + x) >> 1; else l = (l + x) >> 1;
            }
            m->aph += apinc;
        }
        if (part) { bits_gate(m, &l, &r); L[i] = l; R[i] = r; continue; }   /* (el resto, con el bus aparte, abajo) */
        dj_drive(m, &l, &r, drive);
        bits_gate(m, &l, &r);
        int32_t a = l < 0 ? -l : l, b = r < 0 ? -r : r;
        if (b > a) a = b;
        if (a > pk) pk = a;
        L[i] = l; R[i] = r;
    }
    if (part) {                       /* pistas elegidas: la cinta oye solo esas; luego entran las demás y sigue el bus */
        fg_mix_tape(m, L, R, n); m->tdone = 1;
        for (unsigned i = 0; i < n; i++) {
            int32_t l = L[i] + dry_l[i], r = R[i] + dry_r[i];
            dj_drive(m, &l, &r, drive);
            int32_t a = l < 0 ? -l : l, b = r < 0 ? -r : r;
            if (b > a) a = b;
            if (a > pk) pk = a;
            L[i] = l; R[i] = r;
        }
    }
    /* compresor por bloque: ataque inmediato, regreso ~150 ms */
    if (pk > m->comp_env) m->comp_env = pk; else m->comp_env -= (m->comp_env >> 4);
    int32_t thr = (int32_t)(((int64_t)32767 << 16) / (int64_t)fg_exp2_q16(m->fx[FGF_COMP] * 4u * 65536u / 127u));   /* 0 .. -24 dB */
    int32_t want = m->comp_env > thr ? (int32_t)(((int64_t)thr << 12) / m->comp_env) : 4096;
    int32_t makeup = (int32_t)((fg_exp2_q16(m->fx[FGF_COMP] * 2u * 65536u / 127u)) >> 4);   /* hasta +12 dB, Q12 */
    int32_t g0 = m->comp_gain, gstep = (want - g0) / (int32_t)n;
    for (unsigned i = 0; i < n; i++) {
        g0 += gstep;
        int32_t gm = (int32_t)(((int64_t)g0 * makeup) >> 12);
        int32_t l = (int32_t)(((int64_t)L[i] * gm) >> 12), r = (int32_t)(((int64_t)R[i] * gm) >> 12);
        outl[i] += fg_soft(l * 2 / 3); outr[i] += fg_soft(r * 2 / 3);
    }
    m->comp_gain = want;
}

/* Cinta: lo que suena se graba siempre; los FX de cinta repiten en loop el último pedazo (1/16, 1/32 o el tresillo de
 * 1/16) */
void fg_mix_tape(fg_mix_t *m, int32_t *outl, int32_t *outr, unsigned n)
{
    if (m->tdone) { m->tdone = 0; return; }                    /* (ya corrió dentro del render, solo con las pistas elegidas) */
    uint32_t tape = m->perf & FGP_TAPE, scat = !tape && (m->perf & FGP_SCATTER), bph = m->bph, first = 0;
    m->bph += m->binc * n;                                     /* (la fase corre aquí: después del render, una vez por tramo) */
    if (scat && !(m->tape_prev & FGP_SCATTER)) {               /* SCATTER: la cinta se queda quieta */
        m->anchor = m->capw; m->scl = m->scp = 0;
        if (m->bsync && m->step) {                             /* tocando: el primer pedazo acaba en la rejilla */
            unsigned sh = m->pk[11][0] < 43u ? 0u : m->pk[11][0] < 86u ? 1u : 2u;
            first = grid_rem(bph, 4u << sh, m->step >> sh);
            if (first < 256u) first += m->step >> sh;
        }
    }
    if (tape != (m->tape_prev & FGP_TAPE) && tape) {
        unsigned bit = (tape & FGP_STUT32) ? 7u : (tape & FGP_STUT16T) ? 8u : 6u, k = m->pk[bit][0];   /* K1: de un cuarto a dos veces el pedazo */
        uint32_t len = bit == 7u ? m->step / 2u : bit == 8u ? m->step * 2u / 3u : m->step;
        m->loop_len = k < 32u ? len / 4u : k < 56u ? len / 2u : k < 80u ? len : len * 2u;
        if (m->loop_len < 64u) m->loop_len = 64u;
        m->anchor = m->capw; m->rpos = 0; m->scl = 0;
        if (m->bsync) {   /* tocando: sigue en vivo hasta la siguiente línea de la rejilla y desde ahí repite lo que acaba de sonar */
            unsigned per = (bit == 7u ? 8u : bit == 8u ? 6u : 4u) * (k < 32u ? 4u : k < 56u ? 2u : 1u);
            uint32_t g = m->loop_len < len ? m->loop_len : len, rem = grid_rem(bph, per, g);
            if (rem > m->loop_len) rem = m->loop_len;
            m->anchor = m->capw + rem - 4u;                    /* (4 atrás: los pares de la cinta ya completos) */
            m->rpos = (uint64_t)(m->loop_len - rem) << 32;
        }
    }
    m->tape_prev = tape | (scat ? FGP_SCATTER : 0u);
    for (unsigned i = 0; i < n; i++) {
        if (!scat) {                                           /* (con SCATTER la cinta se queda quieta) */
            if (m->capw & 1u) {                                /* cada par: su promedio, a 22 kHz (la mitad de memoria) */
                uint32_t k = (m->capw >> 1) & (FG_CAP / 2u - 1u);
                m->capl[k] = (int16_t)fg_clamp16((m->cpl + outl[i]) >> 1);
                m->capr[k] = (int16_t)fg_clamp16((m->cpr + outr[i]) >> 1);
            } else { m->cpl = outl[i]; m->cpr = outr[i]; }
            m->capw++;
        }
        int32_t target = tape || scat ? 32767 : 0;
        m->xf += (target - m->xf) >> 6;                        /* ~3 ms de cruce: sin clics */
        if (m->xf < 8 && !tape && !scat) { m->scl = 0; continue; }
        if (scat || (!tape && m->scl)) {                       /* SCATTER: pedazos de lo último que sonó, revueltos (y su salida) */
            if (m->scp >= m->scl) {
                uint32_t z = fg_rand(&m->seed), sh = (m->pk[11][0] < 43u ? 0u : m->pk[11][0] < 86u ? 1u : 2u) + ((z & 3u) == 3u);
                uint32_t len = (m->step ? m->step : 5512u) >> sh;   /* K1: pedazos más cortos */
                if (first) { len = first; first = 0; }   /* (y desde ahí, pedazos de la rejilla) */
                if (len > FG_CAP / 2u) len = FG_CAP / 2u;
                if (len < 256u) len = 256u;
                m->scl = len; m->scp = 0;
                m->scb = len + 64u + (z >> 8) % (FG_CAP - 128u - len);
                m->scrv = (uint8_t)(((z >> 4) & 127u) < m->pk[11][1] / 2u ? 1u : (z >> 28) == 0u ? 2u : 0u);   /* K2: más al revés; a veces un hueco */
            }
            uint32_t p = m->scrv == 1u ? m->scl - 1u - m->scp : m->scp, e = m->scp < m->scl - m->scp ? m->scp : m->scl - m->scp;
            uint32_t k = ((m->anchor - m->scb + p) >> 1) & (FG_CAP / 2u - 1u);
            int32_t g = m->scrv == 2u ? 0 : e >= 128u ? 32767 : (int32_t)(e << 8);
            int32_t l = fg_mul15(m->capl[k], g), r = fg_mul15(m->capr[k], g);
            m->scp++;
            outl[i] += fg_mul15(l - outl[i], m->xf);
            outr[i] += fg_mul15(r - outr[i], m->xf);
            continue;
        }
        if (!m->loop_len) continue;
        int64_t L = (int64_t)m->loop_len << 32, rp = (int64_t)m->rpos + ((int64_t)1 << 32);
        while (rp >= 0) rp -= L;
        while (rp < -L) rp += L;
        uint32_t back = (uint32_t)(-(rp >> 32));
        m->rpos = (uint64_t)rp;
        uint32_t pos = m->anchor - back - 2u;                   /* (dos atrás: el par de la cabeza puede no estar completo) */
        uint32_t fr = (pos & 1u) << 15;
        uint32_t i0 = (pos >> 1) & (FG_CAP / 2u - 1u), i1 = (i0 + 1u) & (FG_CAP / 2u - 1u);
        int32_t l = m->capl[i0] + (int32_t)(((int64_t)(m->capl[i1] - m->capl[i0]) * (int32_t)fr) >> 16);
        int32_t r = m->capr[i0] + (int32_t)(((int64_t)(m->capr[i1] - m->capr[i0]) * (int32_t)fr) >> 16);
        outl[i] += fg_mul15(l - outl[i], m->xf);
        outr[i] += fg_mul15(r - outr[i], m->xf);
    }
}
