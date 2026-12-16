/* Prueba en la Mac del audio USB de 8 pistas a 48 kHz (build `./build.sh mt`, FELUCCA_UAC_MT con FELUCCA_UAC_48K):
 * vendor/Felucca/firmware/src/usb.c compilado aquí como en el aparato (sin tocar el SIE), como tests/uac_test.c de
 * Felucca hace con el estéreo.
 *   descriptores  8 canales, 44100 y 48000 Hz, paquete máximo 768 bytes (48 cuadros)
 *   remuestreo    cada cuadro de salida de las 8 pistas contra un remuestreador de doble precisión con el
 *                 prototipo calculado aquí (62 / 57, 16 taps, Kaiser 8.25, 20.75 kHz), +-1 LSB; ganancia de
 *                 1 a 18 kHz y SNR de senos (alias incluidos); costo en instrucciones por cuadro (Mac)
 *   anillo 48     renders a la tasa del I2S (24 MHz / 544) con tiempos al azar de 7 a 85 % de una mitad,
 *                 paquetes a 1 kHz: solo 47 y 48 cuadros (nunca 49), todo cuadro en orden contra la referencia,
 *                 sin underrun ni overrun; con el reloj del aparato 200 ppm rápido y lento
 *   cambio        48 -> 44.1 -> 48 a media grabación (44.1: las pistas tal cual, bit por bit), con renders de hasta
 *                 85 % también a 44.1: el render de la caja es entero antes de su primer trozo (fgbox.c), así que la
 *                 banda del anillo debe cubrir los paquetes de todo un render
 *   tono          FELUCCA_UAC_TONE no se prueba aquí (tools/uac_tone_check.py, grabando en la Mac)
 *   cc -O2 -DHALF_FRAMES=128 uac48mt_test.c -lm && ./a.out */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif
#ifndef HALF_FRAMES
#define HALF_FRAMES 128u
#endif
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#define FELUCCA_OTA 0
#define FELUCCA_CDC 0
#define FELUCCA_UAC 1
#define FELUCCA_UAC_MT 1
static void fm1_delay_ms(uint32_t ms) { (void)ms; }
#pragma GCC diagnostic ignored "-Wint-to-pointer-cast"
#include "../../vendor/Felucca/firmware/src/usb.c"

#if !FELUCCA_UAC_48K
#error "el build de 8 pistas debe ofrecer 48 kHz"
#endif

static int fails;
static int check(const char *what, int ok)
{
    printf("%-78s %s\n", what, ok ? "ok" : "FALLA");
    if (!ok)
        fails++;
    return ok;
}
static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

/* ---------------------------------------------------------------- descriptores --- */
static void test_descriptores(void)
{
    const uint8_t *c = CFG_DESC_PLAIN;
    uint32_t n = sizeof CFG_DESC_PLAIN, off, fmt = 0, ep = 0, it = 0;
    char s[120];
    for (off = 0; off + 2 <= n && c[off]; off += c[off]) {
        const uint8_t *d = c + off;
        if (d[1] == 0x24 && d[2] == 2 && d[0] == 14 && d[3] == 1)       /* AS type I, 2 tasas */
            fmt = d[4] == 8 && d[5] == 2 && d[6] == 16 && d[7] == 2 && (d[8] | d[9] << 8 | d[10] << 16) == 44100u &&
                  (d[11] | d[12] << 8 | d[13] << 16) == 48000u;
        if (d[1] == 0x24 && d[2] == 2 && d[0] == 12)                    /* terminal de entrada */
            it = d[7] == 8;
        if (d[1] == 5 && d[2] == 0x84)
            ep = le16(d + 4);
    }
    check("formato: 8 canales, 16 bit, 44100 y 48000 Hz", fmt);
    check("terminal de entrada: 8 canales", it);
    snprintf(s, sizeof s, "EP4: paquete máximo %u bytes (48 cuadros x 16)", ep);
    check(s, ep == 768u && UA_MAXF == 48u);
    snprintf(s, sizeof s, "bcdDevice 3.%02X: audio, 48 kHz, AS primero, 8 pistas", BCD_LO(0));
    check(s, BCD_LO(0) == 0x68u);
}

/* -------------------------------------------------------- la referencia (double) --- */
#define RL 62u
#define RM 57u
#define RN 16u
static double H[RL * RN];
static double bessel_i0(double x)
{
    double s = 1, t = 1;
    for (int k = 1; k < 40; k++) {
        t *= (x / (2 * k)) * (x / (2 * k));
        s += t;
    }
    return s;
}
static void proto_init(void)
{
    const double fc = 20750.0 / (44100.0 * RL), beta = 8.25;
    uint32_t n = RL * RN, i;
    double sum = 0;
    for (i = 0; i < n; i++) {
        double t = i - (n - 1) / 2.0, x = 2 * fc * t, r = 2.0 * i / (n - 1) - 1;
        double sinc = x == 0 ? 1 : sin(M_PI * x) / (M_PI * x);
        H[i] = 2 * fc * sinc * bessel_i0(beta * sqrt(1 - r * r)) / bessel_i0(beta);
        sum += H[i];
    }
    for (i = 0; i < n; i++)
        H[i] *= RL / sum;
    for (uint32_t p = 0; p < RL; p++) {                  /* cada fase suma 1, el resto en su tap mayor (como la tabla) */
        double ps = 0, big = 0;
        uint32_t m, at = p;
        for (m = 0; m < RN; m++) {
            ps += H[p + RL * m];
            if (fabs(H[p + RL * m]) > big)
                big = fabs(H[p + RL * m]), at = p + RL * m;
        }
        H[at] += 1.0 - ps;
    }
}
/* la salida k (desde el primado): fase (k * 57) % 62, su entrada más nueva floor(k * 57 / 62) */
static double ref_out(uint64_t k, double (*x)(int64_t, int, void *), int t, void *ctx)
{
    uint32_t p = (uint32_t)((k * RM) % RL), m;
    int64_t b = (int64_t)(k * RM / RL);
    double y = 0;
    for (m = 0; m < RN; m++)
        if (b - (int64_t)m >= 0)
            y += H[p + RL * m] * x(b - (int64_t)m, t, ctx);
    return y;
}
static int32_t s16r(double v)
{
    v = floor(v + 0.5);
    return v > 32767 ? 32767 : v < -32768 ? -32768 : (int32_t)v;
}

/* --------------------------------------------- las pistas (lo que da fg_box) --- */
static int32_t trk[8][HALF_FRAMES];
static uint64_t prod_n;                                  /* cuadros de 44.1 producidos desde el inicio */
static uint64_t n0;                                      /* ... cuando se primó el anillo */
static uint32_t lcg = 12345;
/* pista t, cuadro i (absoluto): un patrón que ve cualquier cuadro perdido, repetido o fuera de lugar; las 8
 * distintas (ruido de periodo propio y nivel propio), int32 como fg_box, más fuerte que 16 bit en la 8 */
static int32_t trk_val(uint64_t i, int t)
{
    uint32_t v = (uint32_t)(i * 2654435761u + (uint32_t)t * 40503u);
    v ^= v >> 13;
    v *= 0x5bd1e995u;
    v ^= v >> 15;
    int32_t a = (int32_t)(v & 0xFFFFu) - 32768;
    return t == 7 ? a * 3 : a >> (t & 3);
}
static double ring_x(int64_t i, int t, void *ctx)        /* la entrada de 16 bit que usa el FIR (6 dB abajo) */
{
    (void)ctx;
    return (double)uac_s16(trk_val(n0 + (uint64_t)i, t) >> 1);
}
static void render_block(uint32_t o)                     /* uac_tap de un trozo de 32 (fgbox.c pone el offset) */
{
    uac_stem_off = o;
    uac_tap(0, 32u);
}
static void render_half_fill(void)
{
    uint32_t i, t;
    for (i = 0; i < HALF_FRAMES; i++)
        for (t = 0; t < 8u; t++)
            trk[t][i] = trk_val(prod_n + i, (int)t);
}

/* ------------------------------------------------------------ el consumidor --- */
static uint32_t sizes[64], npk, bad, zero;
static uint64_t k48;                                     /* cuadros de 48 kHz recibidos desde el primado */
static uint64_t c44, c44bad;                             /* 44.1: cuadros y cuadros mal */
static uint64_t c44_next;
static int c44_sync;
static void take_packet(void)
{
    uint32_t d[UA_MAXF * UA_W + 8], i, t, primed = uac.go && uac.ring48 == uac.r48, n = uac_packet(d);
    sizes[n]++;
    npk++;
    for (i = 0; i < n; i++) {
        const uint32_t *f = &d[i * UA_W];
        if (uac.r48) {
            if (!primed || k48 < UA_PRIME48) {
                for (t = 0; t < UA_W; t++)
                    bad += f[t] != 0;
                zero++;
                k48 += primed;
                continue;
            }
            for (t = 0; t < 8u; t++) {
                int32_t y = (int16_t)(f[t / 2u] >> (16u * (t & 1u)));
                if (abs(y - s16r(ref_out(k48 - UA_PRIME48, ring_x, (int)t, 0))) > 1) {
                    bad++;
                }
            }
            k48++;
        } else {                                         /* 44.1: las pistas tal cual (después del silencio) */
            int32_t y0 = (int16_t)f[0];
            if (!primed || (!c44_sync && f[0] == 0 && f[1] == 0 && f[2] == 0 && f[3] == 0)) {
                zero++;
                continue;
            }
            if (!c44_sync) {                             /* el primer cuadro con música: ¿cuál es? */
                uint64_t j;
                for (j = prod_n > 4096u ? prod_n - 4096u : 0; j < prod_n; j++)
                    if (uac_s16(trk_val(j, 0) >> 1) == y0 && uac_s16(trk_val(j, 1) >> 1) == (int16_t)(f[0] >> 16))
                        break;
                c44_next = j;
                c44_sync = 1;
            }
            for (t = 0; t < 8u; t++)
                if ((int16_t)(f[t / 2u] >> (16u * (t & 1u))) != uac_s16(trk_val(c44_next, (int)t) >> 1))
                    c44bad++;
            c44_next++;
            c44++;
        }
    }
}

/* -------------------------------------------------------------- el reloj --- */
static double fs_dev = 24e6 / 544;                       /* el I2S: 44 117.6 Hz */
static uint64_t now_ns, next_half, next_pkt, next_block, rend_len;
static uint32_t blocks_left, blk_o;
#define HALF_NS ((double)HALF_FRAMES / fs_dev * 1e9)
static void run(uint32_t ms, double load_max)
{
    uint64_t end = now_ns + (uint64_t)ms * 1000000u;
    while (now_ns < end) {
        uint64_t t = end;
        if (next_half < t)
            t = next_half;
        if (blocks_left && next_block < t)
            t = next_block;
        if (next_pkt < t)
            t = next_pkt;
        now_ns = t;
        if (now_ns >= end)
            break;
        if (now_ns == next_half) {
            int primed = uac.go && uac.ring48 == uac.r48;
            next_half += (uint64_t)HALF_NS;
            lcg = lcg * 1103515245u + 12345u;
            rend_len = (uint64_t)(HALF_NS * (0.07 + (load_max - 0.07) * ((lcg >> 8) % 1000u) / 1000.0));
            uac_render_start();
            if (!primed && uac.go) {                     /* primado ahora: lo siguiente que se renderiza es k = 0 */
                n0 = prod_n;
                k48 = 0;
            }
            render_half_fill();
            blocks_left = HALF_FRAMES / 32u;
            blk_o = 0;
            next_block = now_ns + rend_len;              /* el render entero, luego los 4 trozos (fgbox.c) */
        } else if (blocks_left && now_ns == next_block) {
            render_block(blk_o);
            blk_o += 32u;
            if (--blocks_left == 0)
                prod_n += HALF_FRAMES;
            next_block += blocks_left ? 1000u : 0u;
        } else if (now_ns == next_pkt) {
            lcg = lcg * 1103515245u + 12345u;
            next_pkt = (now_ns / 1000000u + 1u) * 1000000u + (lcg >> 8) % 500000u;
            take_packet();
        }
    }
}

static uint64_t instr_now(void)
{
#ifdef __APPLE__
    struct rusage_info_v4 ri;
    if (!proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri))
        return ri.ri_instructions;
#endif
    return 0;
}

/* ------------------------------------------------------------- remuestreo --- */
static double sine_amp = 0, sine_f = 0;
static int sine_t = 0;
static int32_t sine_val(uint64_t i, int t)
{
    return t == sine_t ? (int32_t)lrint(sine_amp * sin(2 * M_PI * sine_f * (double)i / fs_dev)) : 0;
}
/* un seno en la pista t (int32, 0 dBFS = 65534: la pista sale 6 dB abajo), n salidas: ganancia y SNR (todo lo
 * que no es el seno: alias, cuantización) con un ajuste de mínimos cuadrados */
static void sine_run(double f, int t, double *gain_db, double *snr_db)
{
    static int32_t y[60000];
    uint32_t i, k = 0, w0, n = 0, c;
    double sc = 0, ss = 0, cc = 0, ys = 0, yc = 0, a, b, e = 0, p = 0;
    sine_f = f;
    sine_t = t;
    sine_amp = 0.891 * 65534;                            /* -1 dBFS en la salida */
    memset(&rs, 0, sizeof rs);
    w0 = ua_w;
    ua_r = ua_w;
    uac.feed = 1;
    uac.ring48 = 1;
    for (i = 0; n < 55000u && i < 60000u; i += 32u) {
        for (c = 0; c < 32u; c++)
            for (uint32_t tt = 0; tt < 8u; tt++)
                trk[tt][c] = sine_val(i + c, (int)tt);
        uac_stem_off = 0;
        uac_tap(0, 32u);
        for (; ua_r != ua_w; ua_r++, n++)
            y[n] = (int16_t)(UA_AT(ua_r)[t / 2] >> (16u * (t & 1u)));
    }
    (void)w0;
    for (i = 2000; i < n; i++, k++) {                    /* (fuera el arranque del FIR) */
        double ph = 2 * M_PI * f * i / (fs_dev * 62.0 / 57.0), s_ = sin(ph), c_ = cos(ph);
        ss += s_ * s_; cc += c_ * c_; sc += s_ * c_; ys += y[i] * s_; yc += y[i] * c_;
    }
    a = (ys * cc - yc * sc) / (ss * cc - sc * sc);
    b = (yc * ss - ys * sc) / (ss * cc - sc * sc);
    for (i = 2000; i < n; i++) {
        double ph = 2 * M_PI * f * i / (fs_dev * 62.0 / 57.0), m = a * sin(ph) + b * cos(ph);
        e += (y[i] - m) * (y[i] - m);
        p += m * m;
    }
    *gain_db = 20 * log10(sqrt(a * a + b * b) / (0.891 * 32767));
    *snr_db = 10 * log10(p / e);
}

static void test_remuestreo(void)
{
    static const double F[] = {100, 1000, 5000, 10000, 15000, 16000, 18000};
    double g, snr, gmin = 0, snrmin = 200;
    char s[140];
    uint32_t i, n_in = 0, n_out = 0;
    uint64_t i0, i1;
    proto_init();
    for (i = 0; i < sizeof F / sizeof F[0]; i++) {
        sine_run(F[i], (int)(i % 8u), &g, &snr);
        snprintf(s, sizeof s, "  %5.0f Hz -1 dBFS (pista %u): ganancia %+.3f dB, SNR %.1f dB", F[i], i % 8u + 1u, g, snr);
        if (F[i] > 16000)                                /* (su imagen cae en 21.9 kHz, arriba de lo audible) */
            snprintf(s, sizeof s, "  %5.0f Hz -1 dBFS (pista %u): ganancia %+.3f dB", F[i], i % 8u + 1u, g);
        check(s, F[i] <= 16000 ? g > -0.25 && g < 0.05 && snr > 80 : g > -1.4);
        if (F[i] <= 16000 && g < gmin)
            gmin = g;
        if (F[i] <= 16000 && snr < snrmin)
            snrmin = snr;
    }
    snprintf(s, sizeof s, "plano hasta 16 kHz (%.2f dB), SNR 100 Hz .. 16 kHz >= %.1f dB (alias y cuantización)", gmin,
             snrmin);
    check(s, gmin > -0.25 && snrmin > 80);

    /* costo en la Mac: 1 s de las 8 pistas */
    memset(&rs, 0, sizeof rs);
    ua_r = ua_w;
    for (i = 0; i < HALF_FRAMES; i++)
        for (uint32_t t = 0; t < 8u; t++)
            trk[t][i] = trk_val(i, (int)t);
    i0 = instr_now();
    for (i = 0; i < 44100u; i += 32u) {
        uint32_t w = ua_w;
        uac_stem_off = (i / 32u % 4u) * 32u;
        uac_tap(0, 32u);
        n_out += ua_w - w;
        n_in += 32u;
        ua_r = ua_w;
    }
    i1 = instr_now();
    snprintf(s, sizeof s, "  salidas / entradas: %u / %u (62 / 57 = %.5f)", n_out, n_in, 62.0 / 57.0);
    check(s, fabs((double)n_out / n_in - 62.0 / 57.0) < 0.001);
    if (i1 > i0)
        printf("  costo (Mac, arm64): %.0f instrucciones por cuadro de 48 kHz (las 8 pistas)\n",
               (double)(i1 - i0) / n_out);
    uac.feed = 0;
    uac.ring48 = 0;
}

/* ------------------------------------------------------------- anillo a 48 --- */
static void stream_48(const char *nombre, double fs, uint32_t ms)
{
    uint32_t i, sum, base;
    double mean;
    char s[200];
    fs_dev = fs;
    memset(sizes, 0, sizeof sizes);
    npk = bad = zero = 0;
    base = uac.underruns + uac.overruns;
    uac.adj_up = uac.adj_down = 0;
    run(ms, 0.85);
    for (i = sum = 0; i < 64u; i++)
        sum += sizes[i] * i;
    mean = (double)sum / npk;
    snprintf(s, sizeof s, "%s: paquetes 47:%u 48:%u 49:%u, media %.4f (aparato %.1f Hz -> %.1f)", nombre, sizes[47],
             sizes[48], sizes[49], mean, fs, fs * 62 / 57);
    check(s, sizes[47] + sizes[48] == npk && sizes[49] == 0 && fabs(mean - fs * 62 / 57 / 1000) < 0.002);
    snprintf(s, sizeof s, "  cada cuadro de las 8 pistas = la referencia, en orden (%u mal); sin underrun / overrun",
             bad);
    check(s, bad == 0 && uac.underruns + uac.overruns == base);
    snprintf(s, sizeof s, "  lleno al empezar un render %u..%u (banda %u..%u), +1 %u, -1 %u", uac.fill_lo,
             uac.fill_hi, UA_LO48, UA_HI48, uac.adj_up, uac.adj_down);
    check(s, uac.fill_lo >= UA_MAXF && uac.fill_hi + UA_REND48 + UA_MAXF <= UA_N && uac.adj_up == 0);
}

static void test_anillo48(void)
{
    char s[160];
    uint32_t base;
    usb.config = 1;
    memset(&uac, 0, sizeof uac);
    for (uint32_t t = 0; t < 8u; t++)
        uac_stem[t] = trk[t];
    uac_rate_set(48000);
    uac_stream(1);
    uac.flowing = 1;
    next_half = now_ns + 300000u;
    next_pkt = now_ns + 1000000u;
    run(20000, 0.85);                                    /* asentarse: el lleno baja hasta el piso de la banda */
    stream_48("48 kHz, 60 s, renders de 7 a 85 %", 24e6 / 544, 60000);
    stream_48("48 kHz, aparato 200 ppm rápido, 60 s", 24e6 / 544 * 1.0002, 60000);
    stream_48("48 kHz, aparato 200 ppm lento, 60 s", 24e6 / 544 * 0.9998, 60000);
    fs_dev = 24e6 / 544;

    /* 48 -> 44.1 -> 48 a media grabación */
    uac_rate_set(44100);
    c44 = c44bad = 0;
    c44_sync = 0;
    zero = 0;
    base = uac.underruns + uac.overruns;
    run(20000, 0.85);
    snprintf(s, sizeof s, "cambio a 44.1: primado otra vez, 8 pistas bit por bit (%llu cuadros, %llu mal, %u underruns)",
             (unsigned long long)c44, (unsigned long long)c44bad, uac.underruns + uac.overruns - base);
    check(s, c44 > 19900u * 44u && c44bad == 0 && uac.underruns + uac.overruns == base);
    uac_rate_set(48000);
    memset(sizes, 0, sizeof sizes);
    npk = bad = zero = 0;
    run(3000, 0.85);
    snprintf(s, sizeof s, "cambio a 48: silencio, primado otra vez, todo cuadro = la referencia (%u mal)", bad);
    check(s, bad == 0 && k48 > 2900u * 47u && uac.underruns + uac.overruns == base && sizes[49] == 0);
}

int main(void)
{
    printf("-- audio USB de 8 pistas a 48 kHz (usb.c, FELUCCA_UAC_MT)\n");
    for (uint32_t t = 0; t < 8u; t++)
        uac_stem[t] = trk[t];
    test_descriptores();
    test_remuestreo();
    test_anillo48();
    printf(fails ? "UAC48MT: %d FALLA(S)\n" : "uac48mt: todo ok\n", fails);
    return fails != 0;
}
