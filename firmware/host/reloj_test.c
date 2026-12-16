/* #16: el reloj de Ableton por USB (start, 24 pulsos por negra con el temblor de USB, stop) contra la caja:
 * que siga sonando mientras Ableton toca, que se pare con stop, y que nada se salga de la memoria (ASan) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "fg_box.h"
static fg_box_t B;
static uint8_t VMEM[100000];
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
uint32_t fg_now(void) { return 0; }
static double rms_acc; static unsigned rms_n;
static double pulse_at = -1, pulse_per = 0; static unsigned seed = 1;
static double next_rand(void) { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xFFFF) / 65535.0; }
static uint64_t clk;                                     /* muestras desde el arranque */
static void block(void)
{
    static int32_t o[2 * FG_BLOCK];
    /* los pulsos que llegaron durante este bloque, con su edad (como fgbox.c: en el primer trozo de la mitad) */
    while (pulse_at >= 0 && pulse_at < (double)(clk + FG_BLOCK)) {
        double jit = (next_rand() - 0.5) * 2.0 * 44.1;   /* ±1 ms: los paquetes USB van por milisegundo */
        double t = pulse_at + jit; if (t > clk + FG_BLOCK - 1) t = clk + FG_BLOCK - 1; if (t < clk) t = clk;
        fg_box_clock(&B, 0xF8, (uint32_t)(clk + FG_BLOCK - t), 1);
        pulse_at += pulse_per;
    }
    fg_box_audio(&B, o, FG_BLOCK);
    for (unsigned i = 0; i < 2 * FG_BLOCK; i++) { double v = o[i] / 32768.0; rms_acc += v * v; }
    rms_n += 2 * FG_BLOCK; clk += FG_BLOCK;
}
static void run(unsigned ms) { double acc = 0; for (unsigned i = 0; i < ms; i++) { B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0; while (acc >= FG_BLOCK) { acc -= FG_BLOCK; block(); } fg_box_idle(&B); } }
static double level(unsigned ms) { rms_acc = 0; rms_n = 0; run(ms); return rms_n ? 10 * log10(rms_acc / rms_n + 1e-12) : -120; }
static void start(double bpm) { fg_box_clock(&B, 0xFA, 0, 1); pulse_per = FG_SR * 60.0 / bpm / 24.0; pulse_at = (double)clk + 50; }
static void stop(void) { pulse_at = -1; fg_box_clock(&B, 0xFC, 0, 1); }
int main(void)
{
    int bad = 0; double l;
    fg_box_init(&B, VMEM, 240, 240, 4, 1); fg_box_boot(&B); run(2000);
    B.s.reloj |= 1u; B.ck_in = 1;                        /* RELOJ: seguir el de afuera */
    fg_box_button(&B, FB_PLAY, 1); fg_box_button(&B, FB_PLAY, 0);
    l = level(4000); printf("la caja sola tocando: %.1f dBFS\n", l);
    double ref = l; bad += l < -60;
    const double T[] = {120, 128, 90, 174, 120.37};
    for (unsigned k = 0; k < 5; k++) {
        start(T[k]); run(300);
        l = level(8000);
        printf("Ableton a %.2f BPM: %.1f dBFS, la caja a %u BPM, tocando %d (ext %d, corr %u, saltos %u)\n", T[k], l, B.Q.bpm, B.Q.playing, B.ck_on, (unsigned)B.ck_fix, (unsigned)B.ck_snap);
        bad += l < ref - 20 || !B.Q.playing || (unsigned)(B.Q.bpm - (unsigned)(T[k] + 0.5) + 1) > 2u;
        stop(); run(300);
        printf("  stop: tocando %d\n", B.Q.playing); bad += B.Q.playing;
    }
    /* start sin parar antes (Ableton reinicia el arreglo), y un rato largo */
    start(120); run(2000); start(120); l = level(60000);
    printf("start doble y 60 s: %.1f dBFS, tocando %d\n", l, B.Q.playing); bad += l < ref - 20 || !B.Q.playing;
    stop(); run(500);
    printf(bad ? "FALLAS %d\n" : "todo bien\n", bad);
    return bad;
}
