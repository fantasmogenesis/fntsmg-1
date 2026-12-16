/* Pantalla de la caja (frame() de caja/index.html): el visual de fg_vis por bandas de 16 filas y, encima, los
 * avisos de texto sobre franjas sólidas. Cada cuadro arma una lista corta de rectángulos y textos; cada banda
 * pinta lo que le toca. Sale en RGB565 con los bytes al revés (como lo pide el ST7789). */
#include "fg_box.h"
#include "fg_dsp.h"
#include "fg_font.h"
#include "fg_lang.h"
#include "fg_iconos.h"

#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
static const uint16_t C_FG = RGB(242, 238, 228), C_BG = RGB(11, 11, 10), C_DIM = RGB(150, 146, 138), C_LINE = RGB(70, 68, 64),
                      C_RED = RGB(214, 64, 46);

enum { D_RECT, D_TEXT, D_DOT, D_RRECT, D_ICON, D_CURVE };
typedef struct { uint8_t kind, align; int16_t x, y, w, h; uint16_t col; const fg_font_t *f; char s[44]; } dcmd_t;
#define NDL 112                                            /* (la pantalla que más pide, con los íconos de FX: 68) */
static dcmd_t DL[NDL];
static unsigned nDL;
static inline uint16_t swp(uint16_t c);

static uint32_t utf8(const char **p)
{
    const uint8_t *s = (const uint8_t *)*p;
    uint32_t c = *s++;
    if (c >= 0xC0 && c < 0xE0 && *s) { c = (c & 0x1Fu) << 6 | (*s++ & 0x3Fu); }
    else if (c >= 0xE0 && c < 0xF0 && s[0] && s[1]) { c = (c & 0x0Fu) << 12 | (uint32_t)(s[0] & 0x3Fu) << 6 | (s[1] & 0x3Fu); s += 2; }
    *p = (const char *)s;
    return c;
}
static const fg_glyph_t *glyph(const fg_font_t *f, uint32_t c)
{
    if (c >= 'a' && c <= 'z') c -= 32;                   /* (solo hay mayúsculas) */
    for (unsigned i = 0; i < f->n; i++) if (f->g[i].cp == c) return &f->g[i];
    return 0;
}
static int adv(const fg_font_t *f, const fg_glyph_t *g) { return g ? g->adv + (g->cp == ' ' ? f->size / 6 : 0) : f->size / 3; }   /* (espacios un poco más anchos) */
static int text_w(const fg_font_t *f, const char *s)
{
    int w = 0;
    while (*s) w += adv(f, glyph(f, utf8(&s)));
    return w;
}
static void rect(int x, int y, int w, int h, uint16_t c)
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_RECT; d->x = (int16_t)x; d->y = (int16_t)y; d->w = (int16_t)w; d->h = (int16_t)h; d->col = c;
}
/* fit(): la letra más grande (hasta px) con la que la palabra cabe en maxw; si ni la chica cabe, la chica */
static void text(const char *s0, int x, int y, int px, int maxw, uint16_t c, int right)
{
    static const fg_font_t *const F[4] = {&FG_FONT_XL, &FG_FONT_L, &FG_FONT_M, &FG_FONT_S};
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    fg_tr(s0, d->s, sizeof d->s);                          /* en el idioma del aparato (fg_lang.c) */
    int i = px >= 36 ? 0 : px >= 20 ? 1 : px >= 13 ? 2 : 3;
    while (i < 3 && text_w(F[i], d->s) > maxw) i++;
    d->kind = D_TEXT; d->f = F[i]; d->x = (int16_t)x; d->y = (int16_t)y; d->col = c; d->align = (uint8_t)right;
#ifdef FG_TEXT_LOG
    {   /* (solo en la Mac: firmware/host/textos.c junta cada texto con la pantalla donde sale) */
        void fg_text_log(const char *s0, const char *s, int x, int y, int w, int h);
        int w = text_w(F[i], d->s);
        fg_text_log(s0, d->s, right == 2 ? x - w / 2 : right ? x - w : x, y, w, F[i]->asc + F[i]->desc);
    }
#endif
}
static void number(const char *s, int x, int y, uint16_t c)
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_TEXT; d->f = &FG_FONT_N; d->x = (int16_t)x; d->y = (int16_t)y; d->col = c; d->align = 0;
    unsigned k = 0; while (s[k] && k + 1 < sizeof d->s) { d->s[k] = s[k]; k++; } d->s[k] = 0;
}
static void number_s(const char *s, int x, int y, uint16_t c)   /* letra chica sin traducir (la franja: P02 · 3 · R05) */
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_TEXT; d->f = &FG_FONT_S; d->x = (int16_t)x; d->y = (int16_t)y; d->col = c; d->align = 0;
    unsigned k = 0; while (s[k] && k + 1 < sizeof d->s) { d->s[k] = s[k]; k++; } d->s[k] = 0;
}
static void dot(int x, int y, int r, uint16_t c)
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_DOT; d->x = (int16_t)x; d->y = (int16_t)y; d->w = (int16_t)r; d->col = c;
}
static void rrect(int x, int y, int w, int h, int r, uint16_t c)   /* caja de esquinas redondas (radio r en align) */
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_RRECT; d->align = (uint8_t)r; d->x = (int16_t)x; d->y = (int16_t)y; d->w = (int16_t)w; d->h = (int16_t)h; d->col = c;
}
static int same(const char *a, const char *c) { while (*a && *a == *c) { a++; c++; } return *a == *c; }
static int has(const char *s, const char *w) { for (; *s; s++) { const char *a = w, *c = s; while (*a && *a == *c) { a++; c++; } if (!*a) return 1; } return 0; }
static void band(int h) { rect(0, 240 - h, 240, h, C_BG); rect(0, 240 - h, 240, 1, C_LINE); }

/* ---- lo que dice cada vista (frame() de la caja) ---- */
static void scpy(char *d, const char *s, unsigned cap) { unsigned i = 0; while (s && s[i] && i + 1 < cap) { d[i] = s[i]; i++; } d[i] = 0; }
static void scat(char *d, const char *s, unsigned cap) { unsigned n = 0; while (d[n]) n++; scpy(d + n, s, cap > n ? cap - n : 0); }
static void cati(char *d, int v, unsigned cap)
{
    char t[12]; int n = 0; unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    char o[14]; unsigned k = 0; if (v < 0) o[k++] = '-'; while (n) o[k++] = t[--n]; o[k] = 0;
    scat(d, o, cap);
}
static const char *const TN[8] = {"PISTA 1", "PISTA 2", "PISTA 3", "PISTA 4", "PISTA 5", "PISTA 6", "PISTA 7", "PISTA 8"};
/* (los nombres de los motores: fbx_model_name en fg_box.c; no se traducen) */
static const char *const CONDS[12] = {"SIEMPRE", "1:2", "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4", "FILL", "SIN FILL"};
static const char *const MIXL[4] = {"VOLUMEN", "PANEO", "DELAY", "REVERB"};

static int held(const fg_box_t *b, unsigned id) { return (b->down >> id) & 1u; }
static int fill_lit(const fg_box_t *b) { for (unsigned i = 0; i < 16u; i++) if (((b->perf >> i) & 1u) && fbx_fx_of(b, i) == FBX_PERF_FILL) return 1; return 0; }
/* dónde estás: «EDIT 2/3» (una sola página: solo el nombre) y unas rayitas, la tuya en blanco */
static int page_tag(const fg_box_t *b, char *o, unsigned cap, unsigned *pn, unsigned *np)
{
    if (!fbx_page_tag(b, o, cap, pn, np)) return 0;
    if (*np > 1u) { scat(o, " ", cap); cati(o, (int)*pn + 1, cap); scat(o, "/", cap); cati(o, (int)*np, cap); }
    return 1;
}
static void pips(int xr, int y, unsigned pn, unsigned np)
{
    for (unsigned k = 0; k < np; k++) rect(xr - (int)(np - k) * 14 + 4, y, 10, 3, k == pn ? C_FG : C_LINE);
}
static int heldb(const fg_box_t *b, unsigned i) { return (b->bdown >> i) & 1u; }

/* el arranque: líneas de señal que se enganchan, FNTSMG-1 letra por letra con cortes, el punto rojo; ~2 s */
static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }
static void intro(uint32_t t)
{
    static const char NAME[] = "FNTSMG-1";
    uint32_t f = t / 45u;                                   /* el ruido cambia cada ~45 ms */
    if (t >= 400u && t < 1300u) {                           /* los visuales de las pistas (fg_box_tick les da golpes) */
        for (unsigned i = 0; i < 2u; i++) {
            uint32_t r = hsh(f * 53u + i);
            if (r & 3u) continue;
            int w = 40 + (int)(r >> 8) % 160;
            rect((int)(r >> 16) % (240 - w), (int)(r >> 4) % 240, w, 1, C_FG);
        }
        return;
    }
    rect(0, 0, 240, 240, C_BG);
    if (t < 400u) {                                         /* la señal: rayas que se van juntando hacia el renglón */
        unsigned n = 9u - t / 50u;
        for (unsigned i = 0; i < n; i++) {
            uint32_t r = hsh(f * 131u + i);
            int y = 132 + (int)(r % 200u) - 100, w = 30 + (int)(r >> 8) % 180;
            y = 132 + (y - 132) * (int)(400u - t) / 400;
            rect((int)(r >> 16) % (240 - w), y, w, 1 + (int)(r >> 24) % 3, i == 0 && (f & 1u) ? C_RED : C_FG);
        }
        return;
    }
    t -= 780u;                                              /* el nombre: como si empezara en 520 */
    unsigned k = t < 1080u ? 1u + (t - 520u) / 70u : 8u;    /* letras escritas */
    if (k > 8u) k = 8u;
    char s[12]; unsigned j = 0;
    for (; j < k; j++) s[j] = NAME[j];
    s[j] = 0;
    int jit = 0;
    if (t < 1250u) { uint32_t r = hsh(f * 7u + 3u); jit = (int)(r % 7u) - 3; }
    text(s, 14 + jit, 140, 40, 212, C_FG, 0);
    if (t < 1250u) {                                        /* cortes: franjas del fondo que atraviesan el nombre */
        for (unsigned i = 0; i < 2u; i++) {
            uint32_t r = hsh(f * 977u + i * 31u);
            if (r & 1u) rect(0, 104 + (int)(r >> 4) % 40, 240, 1 + (int)(r >> 12) % 4, C_BG);
        }
        if (k < 8u && (f & 1u)) rect(16 + jit + text_w(&FG_FONT_XL, s), 110, 3, 31, C_FG);   /* el cursor */
    } else {
        if (t < 1450u || (t / 160u) & 1u) dot(14 + text_w(&FG_FONT_XL, NAME) + 12, 127, 5, C_RED);
        rect(14, 160, t < 1700u ? (int)(t - 1250u) * 212 / 450 : 212, 1, C_LINE);
        text("SOBRE FELUCCA", 14, 186, 11, 200, C_DIM, 0);
    }
}

/* SEQ: las 16 teclas del FM-1 en 4×4, de la fila 27 a la 135 (los paneles empiezan en la 140). La luz: blanca = golpe,
 * oscura = vacío, roja = donde va la reproducción. Adentro el redoble, la condición o el % azar; punto = lock, raya roja = acento */
static const uint16_t C_KEY = RGB(58, 52, 52), C_KEYD = RGB(108, 94, 92), C_SLOT = RGB(30, 27, 27), C_KEY1 = RGB(84, 75, 73);
static void seq_grid(const fg_box_t *b, const fg_track_t *tr, const uint8_t *hs, unsigned nhs)
{
    enum { KW = 52, KH = 25, GX = 6, GY = 3, X0 = 7, Y0 = 27 };
    char s[24], t[24];
    int ph = b->playing ? b->pos[b->sel] : -1;
    rect(0, 24, 240, FBX_GRID_END - 24, C_BG);
    for (int i = 0; i < 16; i++) {
        unsigned st_i = b->sp * 16u + (unsigned)i;
        int x = X0 + (i & 3) * (KW + GX), y = Y0 + (i >> 2) * (KH + GY);
        if (st_i >= tr->len) { rrect(x, y, KW, KH, 4, C_SLOT); continue; }
        const fg_step_t *st = &tr->st[st_i];
        int held = 0; for (unsigned k = 0; k < nhs; k++) held |= hs[k] == st_i;
        rrect(x, y, KW, KH, 4, held ? C_KEYD : (i & 3) == 0 ? C_KEY1 : C_KEY);   /* (los pasos 1, 5, 9 y 13: cada tiempo, más claro) */
        rrect(x + 7, y + 5, 6, KH - 10, 3, (int)st_i == ph ? C_RED : st->v ? C_FG : C_SLOT);
        s[0] = 0;
        if (st->r > 1) { scpy(s, "×", sizeof s); cati(s, st->r, sizeof s); }
        if (st->c && st->c < 12) { if (s[0]) scat(s, " ", sizeof s); scat(s, CONDS[st->c], sizeof s); }
        else if (st->p < 100) { if (s[0]) scat(s, " ", sizeof s); cati(s, st->p, sizeof s); scat(s, "%", sizeof s); }
        if (st->u && !s[0]) { if (st->u > 0) scat(s, "+", sizeof s); cati(s, st->u, sizeof s); }
        if (s[0]) {
            fg_tr(s, t, sizeof t);
            if (text_w(&FG_FONT_S, t) > KW - 27) for (int j = 0; t[j]; j++) if (t[j] == ' ') { t[j] = 0; break; }   /* (no cabe: solo el redoble) */
            text(t, x + 19, y + 17, 9, KW - 22, st->v ? C_FG : C_DIM, 0);
        }
        if (st->v == 2) rect(x + 19, y + KH - 5, 12, 2, C_RED);
        int lk = 0; for (int k = 0; k < 12; k++) lk |= st->lk[k] != FG_NONE;
        if (lk) rect(x + KW - 6, y + 3, 3, 3, C_FG);
    }
    int pages = (tr->len + 15) / 16;                       /* qué página de pasos: rayitas abajo */
    if (pages > 1) for (int p = 0; p < pages; p++) rect(X0 + p * 10, Y0 + 4 * (KH + GY) - 1, 7, 2, p == b->sp ? C_FG : C_LINE);
}

/* ---- los 16 íconos de los FX de performance: un objeto por efecto, dibujado en línea y animado ----
 * Cada ícono es una función de (u, v) en un cuadro de diseño de 64×64 (en dieciseisavos: 0..1024) que dice de qué
 * color va ese pixel. Cada banda pinta lo suyo: no hay buffer, el ícono se calcula donde cae. Las líneas nunca bajan
 * de ~1.3 px (en las teclas, los mismos dibujos más gruesos). t: ms; bt: el tiempo (negra) en ms */
enum { IC_NO, IC_FG, IC_RED, IC_DIM };
typedef struct { uint8_t id, st, big, bpm; uint32_t t; } icon_t;   /* (va dentro de dcmd_t.s) */
static int32_t TH;                                         /* el grueso de la línea de este dibujo (Q4) */
#define U(x) ((int32_t)(x) * 16)
static int sq(int32_t a) { return (int)(a * a); }
static int ring_at(int32_t u, int32_t v, int32_t cx, int32_t cy, int32_t r)
{
    int d = sq(u - cx) + sq(v - cy), a = r - TH / 2, b = r + TH / 2;
    return d <= b * b && d >= (a > 0 ? a * a : 0);
}
static int disc_at(int32_t u, int32_t v, int32_t cx, int32_t cy, int32_t r) { return sq(u - cx) + sq(v - cy) <= r * r; }
static int box_at(int32_t u, int32_t v, int32_t x0, int32_t y0, int32_t x1, int32_t y1) { return u >= x0 && u <= x1 && v >= y0 && v <= y1; }
static int frame_at(int32_t u, int32_t v, int32_t x0, int32_t y0, int32_t x1, int32_t y1)   /* el borde de una caja */
{
    int32_t h = TH / 2;
    return box_at(u, v, x0 - h, y0 - h, x1 + h, y1 + h) && !box_at(u, v, x0 + h + 1, y0 + h + 1, x1 - h - 1, y1 - h - 1);
}
static int seg_at(int32_t u, int32_t v, int32_t ax, int32_t ay, int32_t bx, int32_t by)
{
    int32_t r = TH / 2 + 1;                                /* (fuera de la caja de la línea: no, sin dividir) */
    if (u < (ax < bx ? ax : bx) - r || u > (ax > bx ? ax : bx) + r || v < (ay < by ? ay : by) - r || v > (ay > by ? ay : by) + r) return 0;
    int32_t dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, p = (u - ax) * dx + (v - ay) * dy;
    if (p < 0) p = 0;
    if (p > l2) p = l2;
    int32_t q = l2 ? (int32_t)(((uint32_t)p << 8) / (uint32_t)(l2 > 0 ? l2 : 1)) : 0;   /* (Q8, sin división de 64 bits) */
    int32_t cx = ax + dx * q / 256, cy = ay + dy * q / 256;
    return sq(u - cx) + sq(v - cy) <= (TH / 2) * (TH / 2) + 4;
}
static int32_t sinq(uint32_t ph, int32_t amp) { return (fg_sin(ph) * amp) >> 15; }   /* amp·sin */
static uint32_t ihash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }

/* REPITE: n pedazos en fila(s) bajo una flecha que regresa; el que suena en rojo, a la velocidad de lo que repite */
static int IPX, IPY, IPS;                                 /* el pixel que se pinta (dentro del ícono) y el tamaño en px */
static int ic_repite(int32_t u, int32_t v, unsigned cols, unsigned rows, unsigned per_beat, unsigned tri, uint32_t t, uint32_t bt, unsigned big)
{
    unsigned n = cols * rows, cur = (unsigned)((t * per_beat) / (bt ? bt : 500u)) % n;
    /* la rejilla va en pixeles enteros: todas las columnas del mismo ancho y el mismo hueco (en dieciseisavos no salen parejas) */
    int ax = IPS * (big ? 8 : 4) / 64, aw = IPS * (big ? 48 : 56) / 64, ay = IPS * (big ? 30 : 10) / 64, ah = IPS * (big ? 24 : 44) / 64;
    int pw = aw / (int)cols, ph = ah / (int)rows, gx = pw >= 6 ? pw / 4 : 1, gy = rows < 2u ? 0 : ph >= 6 ? ph / 4 : 1;
    if (pw < 2) pw = 2;
    if (ph < 2) ph = 2;
    ax += (aw - pw * (int)cols) / 2; ay += (ah - ph * (int)rows) / 2;
    int dx = IPX - ax, dy = IPY - ay;
    if (dx >= 0 && dy >= 0 && dx < pw * (int)cols && dy < ph * (int)rows) {
        if (dx % pw >= pw - gx || dy % ph >= ph - gy) return IC_NO;
        unsigned k = (unsigned)(dy / ph) * cols + (unsigned)(dx / pw);
        return k == cur ? IC_RED : k < cur ? IC_FG : IC_DIM;
    }
    if (!big) return IC_NO;                               /* (en la tecla, solo los pedazos: se distinguen por cuántos son) */
    /* la flecha: medio aro arriba que vuelve al principio, y la punta */
    if (v < U(26) && v > U(4) && ring_at(u, v, U(32), U(26), U(20)) && v < U(26)) return IC_FG;
    if (seg_at(u, v, U(12), U(26), U(7), U(19)) || seg_at(u, v, U(12), U(26), U(17), U(20))) return IC_FG;
    if (tri) {                                             /* el tresillo: un «3» chico sobre la flecha */
        if (frame_at(u, v, U(28), U(2), U(36), U(2)) || frame_at(u, v, U(36), U(2), U(36), U(12)) || frame_at(u, v, U(30), U(7), U(36), U(7)) ||
            frame_at(u, v, U(28), U(12), U(36), U(12))) return IC_RED;
    }
    return IC_NO;
}
/* STUTTER: un cassette; los carretes van y vienen a tirones */
static int ic_stutter(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    if (frame_at(u, v, U(6), U(14), U(58), U(50))) return IC_FG;
    if (frame_at(u, v, U(18), U(42), U(46), U(50))) return IC_DIM;
    uint32_t step = bt / 4u ? bt / 4u : 125u, k = t / (step / 2u ? step / 2u : 1u);
    uint32_t ang = (k & 1u) ? 0x18000000u : 0u;              /* adelante y atrás cada 1/32 */
    for (int s = 0; s < 2; s++) {
        int32_t cx = s ? U(42) : U(22), cy = U(29);
        if (ring_at(u, v, cx, cy, U(8))) return IC_FG;
        for (int a = 0; a < 3; a++) {
            uint32_t ph = ang + (uint32_t)a * 0x55555555u;
            int32_t ex = cx + sinq(ph + 0x40000000u, U(7)), ey = cy + sinq(ph, U(7));
            if (seg_at(u, v, cx, cy, ex, ey)) return IC_RED;
        }
    }
    if (seg_at(u, v, U(22), U(37), U(42), U(37))) return IC_DIM;   /* la cinta entre los dos */
    return IC_NO;
}
/* BITS: la onda lisa (tenue) y encima la misma en escalones grandes; cuántos escalones cambia solo */
static int ic_bits(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    if (u < U(4) || u > U(60)) return IC_NO;
    int32_t n = 5 + (int32_t)((t / (bt ? bt : 500u)) % 4u), st = U(56) / n;     /* 5..8 escalones, otro en cada tiempo */
    int32_t k = (u - U(4)) / st, uc = U(4) + k * st + st / 2;
    int32_t y = U(32) - sinq((uint32_t)(uc - U(4)) * 4793490u, U(22));
    int32_t yq = (y + U(4)) / U(8) * U(8);                          /* 8 niveles */
    int32_t k2 = (u - U(4) + TH) / st, uc2 = U(4) + k2 * st + st / 2;
    int32_t y2 = U(32) - sinq((uint32_t)(uc2 - U(4)) * 4793490u, U(22)), yq2 = (y2 + U(4)) / U(8) * U(8);
    if (sq(v - yq) <= sq(TH / 2)) return k == n / 2 ? IC_RED : IC_FG;   /* el escalón */
    if (k2 != k && u - U(4) + TH >= k2 * st && ((v >= yq && v <= yq2) || (v <= yq && v >= yq2))) return IC_FG;   /* la subida */
    int32_t ys = U(32) - sinq((uint32_t)(u - U(4)) * 4793490u, U(22));
    if (sq(v - ys) <= sq(U(1))) return IC_DIM;
    return IC_NO;
}
/* GATE: una barra cortada en persianas que se abren y se cierran al ritmo */
static int ic_gate(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    unsigned k = (unsigned)(t / (bt / 4u ? bt / 4u : 125u));
    if (!box_at(u, v, U(6), U(16), U(58), U(48))) return IC_NO;
    unsigned sl = (unsigned)((u - U(6)) / U(13)); int32_t off = (u - U(6)) % U(13);
    if (off > U(10)) return IC_NO;
    unsigned open = ((sl + k) & 1u) != 0;
    if (open) return frame_at(u, v, U(6) + (int32_t)sl * U(13), U(16), U(6) + (int32_t)sl * U(13) + U(10), U(48)) ? IC_DIM : IC_NO;
    return (sl == k % 4u) ? IC_RED : IC_FG;
}
/* REVERB: un cuarto en alambre y un punto que rebota adentro, con su estela */
static int ic_reverb(int32_t u, int32_t v, uint32_t t)
{
    static const int8_t P[8][2] = {{10, 22}, {40, 22}, {54, 12}, {24, 12}, {10, 52}, {40, 52}, {54, 42}, {24, 42}};
    static const uint8_t E[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (int e = 0; e < 12; e++) {
        const int8_t *a = P[E[e][0]], *b = P[E[e][1]];
        if (seg_at(u, v, U(a[0]), U(a[1]), U(b[0]), U(b[1]))) return (e == 3 || e == 7 || e == 11) ? IC_DIM : IC_FG;   /* (las de atrás tenues) */
    }
    for (int k = 0; k < 4; k++) {                          /* el punto y tres ecos detrás */
        uint32_t tt = t - (uint32_t)k * 90u;
        uint32_t px = (tt / 7u) % 56u, py = (tt / 11u) % 44u;
        int32_t x = U(16) + U(px < 28u ? px : 56u - px), y = U(22) + U(py < 22u ? py : 44u - py);
        if (disc_at(u, v, x, y, k ? U(2) : U(3))) return k ? IC_DIM : IC_RED;
    }
    return IC_NO;
}
/* ECO DUB: un punto que suelta ondas; cada una se aleja y se apaga */
static int ic_eco(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    uint32_t per = bt * 3u / 4u ? bt * 3u / 4u : 375u, ph = t % per;
    int32_t cx = U(12), cy = U(32);
    if (disc_at(u, v, cx, cy, U(4))) return IC_RED;
    if (u < cx) return IC_NO;
    for (int k = 0; k < 4; k++) {
        int32_t r = U(8) + (int32_t)((uint32_t)U(12) * ph / per) + k * U(12);
        if (r > U(52)) continue;
        if (ring_at(u, v, cx, cy, r)) return k < 1 ? IC_FG : (k < 2 ? IC_FG : IC_DIM);
    }
    return IC_NO;
}
/* BANDAS: un banco de barras angostas; el techo tenue, lo que pasa en hueso, el pico de la banda en rojo */
static int ic_bandas(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    if (u < U(4) || u > U(60) || v > U(56)) return IC_NO;
    int32_t c = (u - U(4)) / U(5), off = (u - U(4)) % U(5);
    if (off > U(3)) return IC_NO;
    int32_t peak = (c % 4 == 1) ? U(46) : U(12);              /* el peine: una de cada cuatro pasa */
    int32_t live = peak * (24 + (int32_t)((ihash((uint32_t)c + t / (bt / 4u ? bt / 4u : 120u)) >> 8) & 7u)) / 32;
    if (v < U(56) - peak) return IC_NO;
    if (v >= U(56) - live) return (c % 4 == 1 && v < U(56) - live + U(3)) ? IC_RED : IC_FG;
    return IC_DIM;
}
/* AZAR: un dado que cae en otra cara cada tiempo */
static int ic_azar(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    static const uint16_t F[6] = {0x10, 0x101, 0x111, 0x145, 0x155, 0x16D};   /* (los 9 lugares de los puntos, por filas) */
    unsigned k = (unsigned)(t / (bt ? bt : 500u)), face = ihash(k) % 6u;
    uint32_t ph = t % (bt ? bt : 500u);
    int32_t dy = ph < 120u ? -(int32_t)(120u - ph) * U(6) / 120 : 0;   /* brinca al cambiar */
    int32_t x0 = U(14), y0 = U(14) + dy, x1 = U(50), y1 = U(50) + dy;
    if (frame_at(u, v, x0, y0, x1, y1)) return IC_FG;
    unsigned m = F[face];
    for (unsigned i = 0; i < 9u; i++) if ((m >> i) & 1u) {
        int32_t cx = x0 + U(9) + (int32_t)(i % 3u) * U(9), cy = y0 + U(9) + (int32_t)(i / 3u) * U(9);
        if (disc_at(u, v, cx, cy, U(4))) return i == 4u ? IC_RED : IC_FG;
    }
    return IC_NO;
}
/* BARRIDO: la curva de un pasabajos con su pico de resonancia; el corte va y viene */
static int32_t lp_curve(int32_t u, int32_t fc)
{
    int32_t d = u - fc, y;
    if (d < -U(6)) y = U(24);
    else if (d < U(2)) { int32_t e = d + U(2); y = U(24) - U(10) + sq(e) / U(4) * 10 / 16; if (y > U(24)) y = U(24); }   /* el pico */
    else y = U(14) + d * 2;
    return y;
}
static int ic_barrido(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    uint32_t per = (bt ? bt : 500u) * 2u, ph = t % per;
    int32_t fc = U(14) + (int32_t)((uint32_t)U(36) * (ph < per / 2u ? ph : per - ph) / (per / 2u));
    if (u < U(4) || u > U(60)) return IC_NO;
    if (seg_at(u, v, U(4), U(54), U(60), U(54))) return IC_DIM;     /* el eje */
    int32_t y = lp_curve(u, fc) + U(8), yn = lp_curve(u + U(1), fc) + U(8);
    if (y > U(54)) y = U(54);
    if (yn > U(54)) yn = U(54);
    int32_t lo = y < yn ? y : yn, hi = y < yn ? yn : y;
    if (v >= lo - TH / 2 && v <= hi + TH / 2) return (u > fc - U(3) && u < fc + U(3)) ? IC_RED : IC_FG;
    if (v > hi && v < U(54) && ((u / U(2) + v / U(2)) & 3) == 0) return IC_DIM;   /* lo que pasa, rayado */
    return IC_NO;
}
/* SIN BAJOS: la curva de un pasaaltos (el espejo de BARRIDO): lo de la izquierda se va; el corte respira un poco */
/* la fase (Q32) de un vaivén de dos tiempos, en 32 bits */
static uint32_t ph2(uint32_t t, uint32_t bt) { uint32_t p = 2u * (bt ? bt : 500u); return (t % p) * (0xFFFFFFFFu / p); }
static int ic_sinbajos(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    int32_t fc = U(30) + sinq(ph2(t, bt), U(3));
    if (u < U(4) || u > U(60)) return IC_NO;
    if (seg_at(u, v, U(4), U(54), U(60), U(54))) return IC_DIM;
    int32_t y;
    if (u > fc + U(2)) y = U(22);
    else if (u > fc - U(6)) { int32_t e = fc + U(2) - u; y = U(22) - U(6) + sq(e - U(4)) * 6 / U(16); }   /* el pico */
    else y = U(22) + (fc - U(6) - u) * 2;
    if (y > U(54)) y = U(54);
    int32_t yn = u > fc - U(6) ? y : y - 2 * 16;
    int32_t lo = y < yn ? y : yn, hi = y < yn ? yn : y;
    if (v >= lo - TH / 2 && v <= hi + TH / 2) return (u > fc - U(6) && u < fc + U(1)) ? IC_RED : IC_FG;
    if (v > hi && v < U(54) && ((u / U(2) + v / U(2)) & 3) == 0) return IC_DIM;
    return IC_NO;
}
/* PHASER: dos ondas que se corren una sobre otra */
static int ic_phaser(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    if (u < U(4) || u > U(60)) return IC_NO;
    uint32_t ph = (uint32_t)u * 0x500000u;
    int32_t a = U(32) + sinq(ph, U(16)), b = U(32) + sinq(ph + ph2(t, bt), U(16));
    if (sq(v - a) <= sq(TH / 2 + 4)) return IC_FG;
    if (sq(v - b) <= sq(TH / 2 + 4)) return IC_RED;
    return IC_NO;
}
/* SCATTER: un cuadro roto en 3×3 pedazos que cambian de lugar en cada tiempo; uno falta, uno en rojo */
static int ic_scatter(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    static const uint8_t M[6] = {2, 4, 5, 7, 8, 1};
    static unsigned ck = ~0u; static int32_t TX[9], TY[9]; static uint8_t TS[9];   /* (las posiciones se sacan una vez por tiempo) */
    unsigned k = (unsigned)(t / ((bt ? bt : 500u) / 2u + 1u));
    if (k != ck) {
        unsigned m = M[k % 6u], o = (k * 5u) % 9u;
        for (unsigned i = 0; i < 9u; i++) {
            unsigned slot = (i * m + o) % 9u;
            TX[i] = U(7) + (int32_t)(slot % 3u) * U(17) + (int32_t)(ihash(i + k * 9u) % 3u) * U(1) - U(1);
            TY[i] = U(7) + (int32_t)(slot / 3u) * U(17) + (int32_t)(ihash(i * 3u + k) % 3u) * U(1) - U(1);
            TS[i] = i == (k * 4u + 3u) % 9u ? 0 : i == (k * 2u) % 9u ? 2 : 1;   /* 0 falta, 2 rojo */
        }
        ck = k;
    }
    for (unsigned i = 0; i < 9u; i++) {
        int32_t x = TX[i], y = TY[i];
        if (TS[i] && box_at(u, v, x, y, x + U(14), y + U(14))) {
            if (TS[i] == 2) return IC_RED;
            return frame_at(u, v, x, y, x + U(14), y + U(14)) || seg_at(u, v, x + U(3), y + U(11), x + U(11), y + U(3)) ? IC_FG : IC_NO;
        }
    }
    return IC_NO;
}
/* FILL: una tarola (aro de arriba, cuerpo y tensores) y dos baquetas que pegan una y otra, más rápido al final del compás */
static int ic_fill(int32_t u, int32_t v, uint32_t t, uint32_t bt)
{
    uint32_t bar = (bt ? bt : 500u) * 4u, ph = t % bar, div = ph < bar / 2u ? 4u : ph < bar * 3u / 4u ? 8u : 16u;
    unsigned k = (unsigned)(ph * div / bar);
    int32_t cx = U(32), cy = U(36), rx = U(22), ry = U(6);
    /* el parche: una elipse (anillo aplastado) */
    int32_t dv = (v - cy) * rx / ry, du = u - cx, d = sq(du) + sq(dv), a = rx - TH * rx / ry / 2, b = rx + TH * rx / ry / 2;
    if (d <= b * b && d >= a * a) return IC_FG;
    if (u >= cx - rx - TH / 2 && u <= cx + rx + TH / 2 && v > cy && v <= U(54)) {
        if (u <= cx - rx + TH / 2 || u >= cx + rx - TH / 2) return IC_FG;   /* los lados */
        int32_t yb = U(52) - sq(du) * U(4) / sq(rx);                         /* el borde de abajo, curvo */
        if (v >= yb - TH / 2 && v <= yb + TH / 2) return IC_FG;
        int32_t zz = (u - (cx - rx)) % U(8); zz = zz < U(4) ? zz : U(8) - zz;   /* tensores en zigzag */
        int32_t yz = U(42) + zz * 2;
        if (v < yb - TH && sq(v - yz) <= sq(TH / 3 + 4)) return IC_DIM;
    }
    int up0 = k & 1u, up1 = !up0;
    if (seg_at(u, v, up0 ? U(8) : U(12), up0 ? U(6) : U(16), U(26), U(32))) return IC_FG;   /* baqueta izquierda */
    if (seg_at(u, v, up1 ? U(56) : U(52), up1 ? U(6) : U(16), U(38), U(32))) return IC_FG;   /* derecha */
    int32_t hx = up0 ? U(38) : U(26);                      /* el golpe */
    if (seg_at(u, v, hx, U(26), hx, U(20)) || seg_at(u, v, hx - U(5), U(27), hx - U(9), U(22)) || seg_at(u, v, hx + U(5), U(27), hx + U(9), U(22))) return IC_RED;
    return IC_NO;
}
static int icon_px(const icon_t *ic, int32_t u, int32_t v)
{
    uint32_t t = ic->t, bt = 60000u / (ic->bpm ? ic->bpm : 120u);
    switch (ic->id) {
    case 0: return ic_repite(u, v, 4, 1, 1, 0, t, bt, ic->big);
    case 1: return ic_repite(u, v, 4, 2, 2, 0, t, bt, ic->big);
    case 2: return ic_repite(u, v, 6, 2, 6, 1, t, bt, ic->big);
    case 3: return ic_repite(u, v, 8, 4, 8, 0, t, bt, ic->big);
    case 4: return ic_stutter(u, v, t, bt);
    case 5: return ic_bits(u, v, t, bt);
    case 6: return ic_gate(u, v, t, bt);
    case 7: return ic_reverb(u, v, t);
    case 8: return ic_eco(u, v, t, bt);
    case 9: return ic_bandas(u, v, t, bt);
    case 10: return ic_azar(u, v, t, bt);
    case 11: return ic_barrido(u, v, t, bt);
    case 12: return ic_sinbajos(u, v, t, bt);
    case 13: return ic_phaser(u, v, t, bt);
    case 14: return ic_scatter(u, v, t, bt);
    case 15: return ic_fill(u, v, t, bt);
    case 16: return ic_repite(u, v, 2, 1, 1, 0, t / 2u, bt, ic->big);   /* REPITE 1/2: dos pedazos, uno cada dos tiempos */
    default: return ic_sinbajos(1024 - u, v, t, bt);                         /* SIN AGUDOS: la de SIN BAJOS al revés */
    }
}
static void icon(int x, int y, int s, unsigned id, unsigned st, uint32_t t, unsigned bpm)
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    icon_t ic = {(uint8_t)id, (uint8_t)st, (uint8_t)(s >= 40), (uint8_t)bpm, t};
    d->kind = D_ICON; d->x = (int16_t)x; d->y = (int16_t)y; d->w = (int16_t)s; d->h = (int16_t)s; d->col = 0;
    fg_copy(d->s, &ic, sizeof ic);
}
/* el ícono del motor e (E_* de fg_box.c) en s×s (16, 32 o 48 para que cada pixel quede entero); st como abajo */
static void micon(int x, int y, int s, unsigned e, unsigned st) { if (e < FG_NICON) icon(x, y, s, 64u + e, st, 0, 0); }
/* las perillas con forma (EDIT): la caída, el ataque, el barrido de afinación, la onda, el filtro y su resonancia se
 * dibujan. Las mismas cuentas que estacion/js/formas.js (allá en 0..1, aquí en 0..1024), para que el aparato y la
 * Estación dibujen la misma curva. Se calcula al pintar cada banda: no ocupa memoria */
enum { SH_CAIDA = 1, SH_SIN, SH_ATAQUE, SH_BARRIDO, SH_ONDA, SH_FILTRO, SH_RES };
static int32_t cubo(int32_t u) { if (u < 0) u = 0; if (u > 1024) u = 1024; u = 1024 - u; return u * u / 1024 * u / 1024; }
static int32_t shape_y(unsigned k, int32_t v, unsigned w, int32_t t)   /* t 0..1024 de izquierda a derecha -> 0 abajo..1024 arriba */
{
    switch (k) {
    case SH_CAIDA: case SH_SIN: {                          /* ataque corto y la cola; «SIN CAÍDA» se queda arriba */
        if (t < 41) return t * 1024 / 41;
        return k == SH_SIN ? 1024 : cubo((t - 41) * 1024 / (82 + 942 * v / 1024)); }
    case SH_ATAQUE: { int32_t a = 20 + 461 * v / 1024; return t < a ? t * 1024 / a : cubo((t - a) * 2); }
    case SH_BARRIDO: return 154 + 870 * cubo(t * 1024 / (61 + 614 * v / 1024)) / 1024;   /* la afinación que baja al tono */
    case SH_ONDA: {                                        /* dos ciclos: SENO, TRIÁNGULO, SIERRA, CUADRADA, AZAR */
        int32_t p = (t * 2) & 1023;
        if (w == 0) { int32_t q = p * 2, m = q & 1023, sn = 4 * m * (1024 - m) / 1024; return 512 + (q < 1024 ? 451 : -451) * sn / 1024; }
        if (w == 1) return p < 512 ? 61 + 1802 * p / 1024 : 963 - 1802 * (p - 512) / 1024;
        if (w == 2) return 61 + 901 * p / 1024;
        if (w == 3) return p < 512 ? 942 : 82;
        uint32_t x = (uint32_t)(t * 12 / 1024) * 2654435761u; x ^= x >> 15; x *= 2246822519u;
        return 102 + (int32_t)(819u * ((x >> 24) * 1024u / 255u) / 1024u); }
    case SH_FILTRO: case SH_RES: {                         /* pasa bajos: plano, el pico de la resonancia en el corte, y cae */
        int32_t fc = 102 + 819 * (k == SH_FILTRO ? v : 563) / 1024, q = k == SH_RES ? v : 358, x = t - fc, d = x * 1024 / 46;
        int32_t y = 614 + q * 369 / 1024 * 1024 / (1024 + d * d / 1024) - (x > 0 ? 3277 * x / 1024 : 0);
        return y < 0 ? 0 : y > 1024 ? 1024 : y; }
    }
    return 0;
}
/* qué forma tiene la perilla (por su nombre) y, la onda, cuál */
static unsigned shape_of(const char *l, const char *val, unsigned *w)
{
    static const char *const W[5] = {"SENO", "TRIÁNGULO", "SIERRA", "CUADRADA", "AZAR"};
    if (same(l, "CAÍDA") || same(l, "LIBERACIÓN")) return val[0] == 'S' && val[1] == 'I' && val[2] == 'N' ? SH_SIN : SH_CAIDA;
    if (same(l, "ATAQUE")) return SH_ATAQUE;
    if (same(l, "BARRIDO")) return SH_BARRIDO;
    if (same(l, "FILTRO")) return SH_FILTRO;
    if (same(l, "RESONANCIA")) return SH_RES;
    if (same(l, "ONDA")) for (unsigned k = 0; k < 5; k++) { const char *a = W[k], *c = val; while (*a && *a == *c) { a++; c++; } if (!*a) { *w = k; return SH_ONDA; } }
    return 0;
}
static void curve(int x, int y, int w, int h, unsigned k, int32_t v, unsigned wv)
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    for (unsigned i = 0; i < sizeof d->s; i++) d->s[i] = 0;   /* (el hash de la banda lee todo) */
    d->kind = D_CURVE; d->align = (uint8_t)k; d->x = (int16_t)x; d->y = (int16_t)y; d->w = (int16_t)w; d->h = (int16_t)h; d->col = (uint16_t)v;
    d->f = 0; d->s[0] = (char)wv;
}
/* línea de 2 px en hueso que une columna con columna; el piso en gris */
static void draw_curve(const dcmd_t *d, unsigned y0, uint16_t *px)
{
    int ya = d->y > (int)y0 ? d->y : (int)y0, yb = d->y + d->h < (int)y0 + FG_VIS_BAND ? d->y + d->h : (int)y0 + FG_VIS_BAND;
    if (ya >= yb) return;
    uint16_t fg = swp(C_FG), ln = swp(C_LINE);
    int prev = -1, fl = d->y + d->h - 1;
    for (int i = 0; i < d->w && d->x + i < 240; i++) {
        int32_t f = shape_y(d->align, (int32_t)d->col, (unsigned)d->s[0], i * 1024 / (d->w - 1));
        int y = d->y + d->h - 2 - (int)(f * (d->h - 4) / 1024), a = prev < 0 || prev > y ? y : prev, z = prev < 0 || prev < y ? y : prev;
        prev = y;
        int x = d->x + i;
        if (x < 0) continue;
        if (fl >= ya && fl < yb) px[(fl - (int)y0) * 240 + x] = ln;
        for (int yy = a > ya ? a : ya; yy <= z + 1 && yy < yb; yy++) px[(yy - (int)y0) * 240 + x] = fg;
    }
}
/* st: 0 apagado (todo tenue), 1 prendido, 2 sostenido (sobre rojo: lo rojo va en hueso), 3 prendido sobre hueso (en oscuro) */
static void draw_icon(const dcmd_t *d, unsigned y0, uint16_t *px)
{
    icon_t ic; fg_copy(&ic, d->s, sizeof ic);
    int ya = d->y > (int)y0 ? d->y : (int)y0, yb = d->y + d->h < (int)y0 + FG_VIS_BAND ? d->y + d->h : (int)y0 + FG_VIS_BAND;
    if (ya >= yb) return;
    int s = d->w;
    int32_t th = ic.big ? U(3) : U(5), mn = 1331 / (s > 0 ? s : 1);   /* (≥1.3 px: 1.3·1024/s) */
    TH = th > mn ? th : mn;
    IPS = s;
    uint16_t cf, cr, cd;
    if (ic.st == 0) { cf = C_DIM; cr = C_DIM; cd = RGB(100, 96, 90); }
    else if (ic.st == 2) { cf = C_FG; cr = C_BG; cd = RGB(240, 150, 136); }
    else if (ic.st == 3) { cf = C_BG; cr = C_RED; cd = RGB(150, 140, 128); }
    else { cf = C_FG; cr = C_RED; cd = C_DIM; }
    cf = swp(cf); cr = swp(cr); cd = swp(cd);
    if (ic.id >= 64) {                                     /* el ícono del motor: 16×16 en 1 bit (fg_iconos.h), a escala */
        if (ic.id - 64u >= FG_NICON) return;
        const uint16_t *bm = FG_ICON[ic.id - 64u];
        for (int y = ya; y < yb; y++) {
            uint16_t *row = px + (y - (int)y0) * 240, bits = bm[(y - d->y) * 16 / s];
            if (!bits) continue;
            for (int x = d->x > 0 ? d->x : 0; x < d->x + s && x < 240; x++)
                if (bits >> (15 - (x - d->x) * 16 / s) & 1u) row[x] = cf;
        }
        return;
    }
    for (int y = ya; y < yb; y++) {
        uint16_t *row = px + (y - (int)y0) * 240;
        int32_t v = (int32_t)(y - d->y) * 1024 / s;
        for (int x = d->x; x < d->x + s && x < 240; x++) {
            if (x < 0) continue;
            int32_t u = (int32_t)(x - d->x) * 1024 / s;
            IPX = x - d->x; IPY = y - d->y;
            int c = icon_px(&ic, u, v);
            if (c) row[x] = c == IC_FG ? cf : c == IC_RED ? cr : cd;
        }
    }
}
/* el tiempo de los íconos (ms): sale de la fase del mezclador (dos compases), así lo que se mueve cae en el tiempo del
 * proyecto, igual que el efecto. Parado, la fase corre sola al tempo */
static uint32_t ic_ph, ic_wraps;
static uint32_t icon_time(const fg_box_t *b, unsigned bpm)
{
    uint32_t ph = b->MX.bph, bt = 60000u / (bpm ? bpm : 120u);
    if (ph < ic_ph) ic_wraps++;
    ic_ph = ph;
    return ic_wraps * 8u * bt + (uint32_t)(((uint64_t)ph * (8u * bt)) >> 32);
}
/* FX sostenido: las 16 teclas con el ícono de su efecto (sin texto); al tocar uno o varios, abajo su ícono grande y
 * animado con el nombre. lug < 16: FX pág. 5 LUGARES, la blanca que se elige en hueso y abajo su efecto */
static void fx_icons(const fg_box_t *b, int lug)
{
    enum { KW = 52, KH = 22, GX = 6, GY = 3, X0 = 7, Y0 = 27, BY = 128 };
    unsigned bpm = b->s.bpm;
    uint32_t t = icon_time(b, bpm);
    rect(0, 24, 240, BY - 24, C_BG);
    for (int i = 0; i < 16; i++) {
        int x = X0 + (i & 3) * (KW + GX), y = Y0 + (i >> 2) * (KH + GY);
        unsigned on = lug >= 0 ? i == lug : (b->perf >> i) & 1u, hd = lug < 0 && ((b->perf_held >> i) & 1u);
        rrect(x, y, KW, KH, 4, on && hd ? C_RED : on ? C_FG : C_KEY);
        icon(x + (KW - KH + 2) / 2, y + 1, KH - 2, fbx_fx_of(b, (unsigned)i), on ? (hd ? 2u : 3u) : 0u, on && lug < 0 ? t : 0u, bpm);
        if (lug < 0 && ((b->latch >> i) & 1u)) rect(x + KW - 6, y + 3, 3, 3, on && !hd ? C_BG : C_FG);
    }
    unsigned act[16], n = 0, last = b->perf_last < 16u && ((b->perf >> b->perf_last) & 1u) ? b->perf_last : 16u;
    if (lug >= 0) act[n++] = (unsigned)lug;
    else {
        if (last < 16u) act[n++] = last;
        for (unsigned i = 0; i < 16u; i++) if (((b->perf >> i) & 1u) && i != last) act[n++] = i;
    }
    if (!n) return;                                       /* (sin nada: el visual de siempre abajo) */
    rect(0, BY - 4, 240, 240 - BY + 4, C_BG);
    rect(0, BY - 4, 240, 1, C_LINE);
    if (n == 1) {
        unsigned i = act[0], e = fbx_fx_of(b, i), hd = lug < 0 && ((b->perf_held >> i) & 1u);
        icon(10, BY + 2, 106, e, 1u, t, bpm);
        text(fbx_fx_name(e), 124, BY + 46, 26, 108, hd ? C_RED : C_FG, 0);
        if (lug >= 0) {                                   /* LUGARES: qué blanca es */
            char s[16]; scpy(s, "BLANCA ", sizeof s); cati(s, lug + 1, sizeof s);
            text(s, 124, BY + 74, 11, 108, C_DIM, 0);
            return;
        }
        unsigned nk = e == 0 || e == 1 || e == 10 || e == 15 || e == 16 ? 0u : e <= 4 ? 1u : 2u;
        for (unsigned k = 0; k < nk; k++) {               /* K1 y K2: rayitas, la última en rojo */
            unsigned vv = b->pk[i][k], on = (vv * 10u + 63u) / 127u;
            for (unsigned s = 0; s < 10u; s++) rect(124 + (int)s * 10, BY + 62 + (int)k * 12, 7, 6, s < on ? (s == on - 1u ? C_RED : C_FG) : C_LINE);
        }
        if (b->fxtr != 0xFFu) for (unsigned p = 0; p < 8u; p++)   /* las pistas que lo reciben, si no son todas */
            rect(124 + (int)p * 12, BY + 92, 9, 9, (b->fxtr >> p) & 1u ? C_FG : C_LINE);
    } else if (n == 2) {
        for (unsigned k = 0; k < 2u; k++) {
            unsigned i = act[k], e = fbx_fx_of(b, i);
            icon(14 + (int)k * 116, BY, 94, e, 1u, t, bpm);
            text(fbx_fx_name(e), 61 + (int)k * 116, 234, 11, 110, (b->perf_held >> i) & 1u ? C_RED : C_FG, 2);
        }
    } else {
        unsigned m = n > 4u ? 4u : n;
        for (unsigned k = 0; k < m; k++) {
            unsigned i = act[k], e = fbx_fx_of(b, i);
            icon(6 + (int)k * 58, BY + 10, 54, e, 1u, t, bpm);
            text(fbx_fx_name(e), 33 + (int)k * 58, 234, 11, 56, (b->perf_held >> i) & 1u ? C_RED : C_FG, 2);
        }
        if (n > 4u) { char s[8]; scpy(s, "+", sizeof s); cati(s, (int)n - 4, sizeof s); text(s, 228, BY + 14, 11, 30, C_DIM, 1); }
    }
}
/* la batería, siempre arriba a la derecha: tres rayas como Felucca (531, 561, 591); baja, en rojo. Debajo de 500 es
 * el USB sin batería (o no se sabe): no se dibuja */
static void batt_icon(const fg_box_t *b)
{
    if (b->batt < 500) return;
    int n = b->batt >= 591 ? 3 : b->batt >= 561 ? 2 : b->batt >= 531 ? 1 : 0;
    uint16_t c = b->batt_low_ms ? C_RED : C_FG;
    rect(209, 2, 29, 16, C_BG);
    rect(212, 5, 21, 10, c); rect(213, 6, 19, 8, C_BG); rect(233, 8, 2, 4, c);
    for (int k = 0; k < n; k++) rect(215 + k * 6, 8, 4, 4, c);
}

void fg_box_frame(fg_box_t *b)
{
    uint32_t now = b->now;
    fg_vis_ui_t *u = &b->vui;
    const fg_track_t *tr = &b->Q.pat[b->s.cur].tr[b->sel];
    const unsigned ME = fbx_model_id(b, b->sel, b->s.model[b->sel]);   /* el motor de la pista: su ícono */
    u->now_ms = now;
    u->perf = 0;
    static const uint16_t PM[FBX_FXC] = {FG_VIS_REP4, FG_VIS_REP8, FGP_STUT16T, FGP_STUT32, FGP_STUT16, FGP_BITS, FGP_GATE, FGP_REVW,
                                    FGP_DUB, FGP_SBF, 0, FGP_SWEEP, FGP_LOCUT, FGP_PHASER, FGP_SCATTER, 0, FG_VIS_REP4, 0};   /* (por efecto, no por blanca: LUGARES los cambia) */
    for (unsigned i = 0; i < 16u; i++) if ((b->perf >> i) & 1u) u->perf |= PM[fbx_fx_of(b, i)];
    int chainv = b->page == PG_CHAIN, slotv = b->page == PG_SLOTS;
    u->view = (b->page == PG_PATS || (held(b, FB_HOME) && b->nhome)) && !chainv && !slotv ? FG_VIEW_PAT : b->page == PG_ENV ? FG_VIEW_MIX : FG_VIEW_VIS;
    u->bpm = b->s.bpm; u->sel = b->sel; u->cur = b->s.cur; u->queued = b->queued;
    u->used = 0;
    for (unsigned p = 0; p < FBX_NP; p++)
        for (unsigned t = 0; t < 8; t++) for (unsigned s = 0; s < FG_SEQ_NS; s++) if (b->Q.pat[p].tr[t].st[s].v) { u->used |= (uint16_t)(1u << p); t = 8; break; }
    for (unsigned t = 0; t < 8; t++) for (unsigned i = 0; i < 4; i++) u->mix[t][i] = b->s.mix[t][i];
    u->mute = b->mute; u->solo = b->solo; u->pend = b->pend; u->has_pend = b->has_pend;
    for (int k = 0; k < 4; k++) { u->kmov[k] = b->kmov[k]; b->kmov[k] = (uint16_t)(b->kmov[k] * 7u / 8u); }   /* (se asienta en ~1 s) */
    b->vis.mute = b->intro ? 0 : b->mute; b->vis.solo = b->intro ? 0 : b->solo;
    /* con una rejilla arriba (la secuencia o los efectos) el visual entra completo en lo que queda abajo */
    int seqv = b->seqmode && !b->at_home && !chainv && !slotv && u->view == FG_VIEW_VIS;
    int lugv = !chainv && !slotv && u->view == FG_VIEW_VIS && b->page == PG_FX && b->pn == 4u && !held(b, FB_FX) && !held(b, FB_HOME);   /* FX pág. 5 LUGARES (las blancas eligen el lugar aunque TECLAS esté prendido) */
    int fxv = !lugv && !chainv && !slotv && u->view == FG_VIEW_VIS && !held(b, FB_HOME) && (held(b, FB_FX) || (b->fxmode && b->fxlive && b->page == PG_FX) || (b->fxfijo && !b->at_home));
    if (lugv) fxv = 2;
    if (fxv) seqv = 0;
    if (b->intro || u->view != FG_VIEW_VIS || !(seqv || fxv)) fg_vis_view(&b->vis, 0, 0);
    else fg_vis_view(&b->vis, FBX_GRID_END, b->vis.h - FBX_GRID_END);
    fg_vis_frame(&b->vis, u);

    nDL = 0;
    if (b->intro && now - b->intro_t0 >= 2780u) b->intro = 0;
    if (b->intro) { intro(now - b->intro_t0); goto hash; }
    char s1[44], s2[44];
    uint8_t hs[16]; unsigned nhs = 0;
    for (unsigned k = 0; k < b->nhw; k++) { unsigned s = b->sp * 16u + b->hw[k]; if (s < tr->len) hs[nhs++] = (uint8_t)s; }
    if (chainv) {                                          /* CADENA: 16 filas como en un tracker, la elegida en blanco */
        int on = b->s.chain_on, now_r = fg_box_chain_row(b);
        rect(0, 0, 240, 240, C_BG);
        text("CADENA", 12, 25, 16, 140, C_FG, 0);
        text(on ? "SÍ" : "NO", 228, 25, 16, 80, on ? C_FG : C_DIM, 1);
        rect(0, 35, 240, 1, C_LINE);
        for (int r = 0; r < 16; r++) {
            int x = r < 8 ? 4 : 124, y = 40 + (r & 7) * 22, sel = r == b->crow_cur, has = b->s.crow[r] < FBX_NP;
            uint16_t cn = sel ? C_BG : C_DIM, cp = sel ? C_BG : on ? C_FG : C_DIM;
            if (sel) rect(x, y, 112, 20, C_FG);
            if (r == now_r) rect(x, y, 4, 20, C_RED);
            s1[0] = 0; if (r < 9) scat(s1, "0", sizeof s1); cati(s1, r + 1, sizeof s1);
            text(s1, x + 8, y + 15, 11, 24, cn, 0);
            if (has) {
                scpy(s2, "PATRÓN ", sizeof s2); cati(s2, b->s.crow[r] + 1, sizeof s2);
                text(s2, x + 32, y + 15, 13, 60, cp, 0);
                if (b->s.crep[r] > 1) { scpy(s2, "×", sizeof s2); cati(s2, b->s.crep[r], sizeof s2); text(s2, x + 108, y + 15, 11, 22, cp, 1); }
            } else text("–", x + 32, y + 15, 13, 60, cn, 0);
        }
        text("1 PATRÓN   2 VECES   4 SÍ / NO", 12, 233, 11, 216, C_DIM, 0);
    }
    if (slotv) {                                           /* RANURAS: las 16, llenas en blanco; la tuya con rojo abajo */
        rect(0, 0, 240, 240, C_BG);
        text("RANURAS", 12, 25, 16, 120, C_FG, 0);
        if (b->pdirty) text("NO GUARDADO", 228, 25, 11, 100, C_RED, 1);
        rect(0, 35, 240, 1, C_LINE);
        for (int i = 0; i < 16; i++) {
            int x = 8 + (i & 3) * 58, y = 41 + (i >> 2) * 40, full = (b->slots >> i) & 1u;
            int arm = b->arm && b->arm_i == i && ((now >> 7) & 1u);
            rect(x, y, 50, 32, full ? C_FG : C_LINE);       /* (vacía: el borde es una caja con otra encima) */
            if (!full || arm) rect(x + 2, y + 2, 46, 28, C_BG);
            if (b->proj_slot == i + 1) rect(x, y + 34, 50, 3, C_RED);
            s1[0] = 0; cati(s1, i + 1, sizeof s1);
            text(s1, x + 25 - text_w(&FG_FONT_M, s1) / 2, y + 22, 13, 40, full && !arm ? C_BG : full ? C_FG : C_DIM, 0);
        }
        text("SAVE + 1 A 16 = GUARDAR", 12, 214, 11, 216, C_DIM, 0);
        text("REC + 1 A 16 = BORRAR", 12, 232, 11, 216, C_DIM, 0);
    }
    if (fxv) fx_icons(b, fxv == 2 ? (int)b->lug : -1);
    else if (seqv) seq_grid(b, tr, hs, nhs);
    if (u->view == FG_VIEW_PAT && now < b->ov.until) {     /* PATRONES: el aviso abajo, en lugar del patrón (vaciar, copiar) */
        band(56);
        text(b->ov.label, 12, 206, 11, 216, C_DIM, 0);
        text(b->ov.value, 12, 232, 20, 216, C_FG, 0);
    } else if (u->view == FG_VIEW_PAT) {
        band(34);
        s1[0] = 0;
        if (b->nhome > 1) { scpy(s1, "CADENA  ", sizeof s1); for (unsigned k = 0; k < b->nhome; k++) { if (k) scat(s1, " › ", sizeof s1); cati(s1, b->home_list[k] + 1, sizeof s1); } }
        else if (b->s.chain_on) {
            int now_r = fg_box_chain_row(b), k = 0;
            scpy(s1, "CADENA  ", sizeof s1);
            for (int r = 0; r < 16; r++) {
                if (b->s.crow[r] >= FBX_NP) continue;
                if (k++) scat(s1, " › ", sizeof s1);
                if (r == now_r) scat(s1, "[", sizeof s1);
                cati(s1, b->s.crow[r] + 1, sizeof s1);
                if (r == now_r) scat(s1, "]", sizeof s1);
            }
        }
        else { scpy(s1, "PATRÓN ", sizeof s1); cati(s1, b->s.cur + 1, sizeof s1); if (b->queued != 255 && b->queued != b->s.cur) { scat(s1, "  ›  ", sizeof s1); cati(s1, b->queued + 1, sizeof s1); } }
        text(s1, 12, 229, 16, 216, C_FG, 0);
    } else if (heldb(b, BK_MUTE) && !held(b, FB_FX)) {     /* MUTE: las 8 pistas, cómo están (y cuál cambia al compás) */
        uint8_t want = b->has_pend ? b->pend : b->mute;
        band(72);
        text("TRACKS (MUTES)", 12, 190, 13, 130, C_FG, 0);
        text(b->s.muteq ? "AL COMPÁS" : "INMEDIATOS", 228, 190, 11, 96, C_DIM, 1);
        for (unsigned t = 0; t < 8; t++) {
            int x = 8 + (int)t * 28, so = (b->solo >> t) & 1u, off = ((want >> t) & 1u) || (b->solo && !so);
            int pend = b->has_pend && (((b->pend ^ b->mute) >> t) & 1u) && ((now >> 8) & 1u);
            uint16_t bg = so ? C_RED : off ? C_LINE : C_FG;
            char d[2] = {(char)('1' + t), 0};
            if (!pend) rect(x, 200, 26, 30, bg);
            else { rect(x, 200, 26, 2, C_DIM); rect(x, 228, 26, 2, C_DIM); }
            text(d, x + 8, 221, 13, 20, pend ? C_DIM : so ? C_FG : off ? C_DIM : C_BG, 0);
        }
    } else if ((heldb(b, BK_COPY) || heldb(b, BK_PASTE)) && now >= b->ov.until) {   /* COPIAR / PEGAR: lo que está copiado */
        band(40);
        scpy(s1, heldb(b, BK_COPY) ? "COPIAR" : "PEGAR", sizeof s1);
        text(s1, 12, 226, 15, 100, C_FG, 0);
        s2[0] = 0;
        if (b->copy_kind == 3) scpy(s2, TN[b->copy_idx & 7], sizeof s2);
        else if (b->copy_kind) { scpy(s2, b->copy_kind == 1 ? "PATRÓN " : b->copy_kind == 4 ? "RANURA " : "PASO ", sizeof s2); cati(s2, b->copy_idx + 1, sizeof s2); }
        else scpy(s2, "–", sizeof s2);
        text(s2, 228, 226, 13, 120, C_DIM, 1);
    } else if (nhs && b->seqmode && (b->page == PG_PASO || (b->page == PG_SCL && b->pn == 2u) || now >= b->ov.until)) {
        const fg_step_t *st = &tr->st[hs[0]];              /* el cajón del paso: lo que trae y sus locks, en cualquier página */
        band(100);
        scpy(s1, "PASO ", sizeof s1); cati(s1, hs[0] + 1, sizeof s1);
        if (nhs > 1) { scat(s1, " +", sizeof s1); cati(s1, (int)nhs - 1, sizeof s1); }
        scat(s1, "  ·  ", sizeof s1); scat(s1, TN[b->sel], sizeof s1);
        micon(12, 147, 16, ME, 1);
        text(s1, 34, 160, 13, 140, C_FG, 0);
        if (st->v == 2) text("ACENTO", 228, 160, 11, 80, C_RED, 1);
        else if (!st->v) text("SIN GOLPE", 228, 160, 11, 80, C_DIM, 1);
        static const char *const L[4] = {"CONDICIÓN", "AZAR", "REDOBLE", "DESFASE"};
        static const int CX[4] = {12, 84, 128, 184}, CW[4] = {70, 40, 52, 48};
        char V[4][16];
        scpy(V[0], CONDS[st->c < 12 ? st->c : 0], 16);
        V[1][0] = 0; cati(V[1], st->p, 16); scat(V[1], "%", 16);
        scpy(V[2], "×", 16); cati(V[2], st->r, 16);
        V[3][0] = 0; if (st->u > 0) scat(V[3], "+", 16); cati(V[3], st->u, 16); scat(V[3], "/16", 16);
        for (int k = 0; k < 4; k++) {
            int mod = k == 0 ? st->c != 0 : k == 1 ? st->p != 100 : k == 2 ? st->r != 1 : st->u != 0;
            text(L[k], CX[k], 176, 9, CW[k], C_DIM, 0);
            text(V[k], CX[k], 192, 16, CW[k], mod ? C_FG : C_DIM, 0);
        }
        rect(12, 198, 216, 1, C_LINE);
        int y = 214, x = 12, nl = 0;                       /* los locks, como fichas: «NOMBRE valor» como lo dice la perilla */
        for (unsigned i = 0; i < 12; i++) {
            if (st->lk[i] == FG_NONE) continue;
            char lt[40], lt2[44];
            fbx_lock_text(b, b->sel, i, st->lk[i], lt, sizeof lt); fg_tr(lt, lt2, sizeof lt2);
            int w = text_w(&FG_FONT_S, lt2) + 14;
            if (x + w > 232) { x = 12; y += 17; }
            if (y > 231) break;
            rect(x, y - 11, w - 4, 15, C_LINE);
            number_s(lt2, x + 5, y, C_FG);
            x += w; nl++;
        }
        if (!nl) number_s("SIN LOCKS · GIRA UNA PERILLA", 12, 214, C_DIM);
        int ws = text_w(&FG_FONT_S, "SONIDO –") + 10;      /* (reservado para el lock de sonido, #13) */
        if (!nl || x + ws > 232) { x = 12; y += 17; }
        if (y <= 231) number_s("SONIDO –", x + 5, y, C_LINE);
    } else if (now < b->ov.until && slotv) {                /* RANURAS: el aviso arriba, encima del título (las ranuras se siguen viendo) */
        rect(0, 0, 240, 40, C_BG); rect(0, 40, 240, 1, C_LINE);
        text(b->ov.label, 12, 15, 11, 216, C_DIM, 0);
        text(b->ov.value, 12, 35, 16, 216, C_FG, 0);
    } else if (now < b->ov.until && u->view == FG_VIEW_MIX) {
        rect(0, 0, 240, 40, C_BG); rect(0, 40, 240, 1, C_LINE);
        int ismix = 0;
        for (int i = 0; i < 4; i++) { const char *a = MIXL[i], *c = b->ov.label; while (*a && *a == *c) { a++; c++; } if (!*a && !*c) ismix = 1; }
        s1[0] = 0;
        if (ismix) { scpy(s1, TN[b->sel], sizeof s1); scat(s1, " · ", sizeof s1); }
        scat(s1, b->ov.label, sizeof s1);
        text(s1, 12, 25, 13, 120, C_DIM, 0);
        text(b->ov.value, 228, 28, 22, 100, C_FG, 1);
    } else if (now < b->ov.until) {
        band(100);
        /* label: "A · B" -> A a la izquierda, B tenue a la derecha */
        const char *l = b->ov.label, *dot = 0;
        for (const char *c = l; *c; c++) if ((uint8_t)c[0] == 0xC2 && (uint8_t)c[1] == 0xB7 && c > l && c[-1] == ' ') { dot = c - 1; break; }
        if (dot) {
            unsigned n = (unsigned)(dot - l); if (n > 43) n = 43;
            for (unsigned k = 0; k < n; k++) s1[k] = l[k];
            s1[n] = 0;
            scpy(s2, dot + 4, sizeof s2);                /* " · " son 4 bytes */
            text(s1, 12, 158, 14, 120, C_FG, 0);
            text(s2, 228, 158, 12, 96, C_DIM, 1);
        } else {
            unsigned pn, np;
            text(l, 12, 158, 14, 150, C_FG, 0);
            if (page_tag(b, s2, sizeof s2, &pn, &np) && b->ov.bar >= 0) {   /* (los avisos sin barra no son de una perilla) */
                int w = text_w(&FG_FONT_S, s2);
                number_s(s2, 228 - w, 158, C_DIM);
            }
        }
        unsigned wv = 0, sh = b->page == PG_EDIT && b->ov.bar >= 0 && b->ov.pat < 0 && b->ov.ghost < 0 ? shape_of(b->ov.label, b->ov.value, &wv) : 0;
        if (sh) {                                          /* la perilla con forma: el valor a la izquierda y la curva */
            text(b->ov.value, 11, 206, 40, 100, C_FG, 0);
            curve(120, 172, 108, 56, sh, b->ov.bar > 256 ? 1024 : b->ov.bar * 4, wv);
        } else if (same(b->ov.value, fbx_model_name(b, b->sel, b->s.model[b->sel]))) {   /* el motor nuevo (ALGO): su ícono y su nombre */
            micon(12, 178, 32, ME, 1);
            text(b->ov.value, 56, 210, 40, 172, C_FG, 0);
        } else text(b->ov.value, 11, 202, 40, 218, C_FG, 0);
        if (sh) ;
        else if (b->ov.pat >= 0) {                              /* el patrón del gate: 16 pasos, abiertos en blanco */
            for (int i = 0; i < 16; i++) rect(12 + i * 27 / 2, 214, 11, 12, (b->ov.pat >> i) & 1 ? C_FG : C_LINE);
        } else if (b->ov.bar >= 0) {
            int w = b->ov.bar > 256 ? 216 : b->ov.bar * 216 / 256;
            rect(12, 218, 216, 8, C_LINE); rect(12, 218, w, 8, C_FG);
            if (b->ov.ghost >= 0) rect(12 + (b->ov.ghost > 256 ? 216 : b->ov.ghost * 216 / 256) - 1, 213, 3, 18, C_RED);   /* adónde regresa */
        }
    } else if (now < b->names_until && u->view == FG_VIEW_MIX) {   /* en la mezcla, arriba: abajo están las pistas */
        unsigned pn, np;
        rect(0, 0, 240, 60, C_BG); rect(0, 60, 240, 1, C_LINE);
        if (page_tag(b, s1, sizeof s1, &pn, &np)) { number_s(s1, 12, 55, C_DIM); if (np > 1u) pips(228, 49, pn, np); }
        for (int k = 0; k < 4; k++) {
            int x = 12 + (k % 2) * 116, y = k < 2 ? 19 : 38;
            char d[2] = {(char)('1' + k), 0};
            text(d, x, y, 11, 12, C_DIM, 0);
            text(b->names[k], x + 14, y, 13, 94, C_FG, 0);
        }
    } else if (now < b->names_until) {
        unsigned pn, np;
        if (page_tag(b, s1, sizeof s1, &pn, &np)) {        /* la página arriba de sus perillas */
            band(100);
            if (has(s1, "EDIT")) {                         /* en EDIT, de qué motor son: ícono · nombre · página */
                char mm[24]; fg_tr(fbx_model_name(b, b->sel, b->s.model[b->sel]), mm, sizeof mm);
                micon(12, 147, 16, ME, 1); number_s(mm, 34, 160, C_FG);
                number_s(s1, 40 + text_w(&FG_FONT_S, mm), 160, C_DIM);
            } else number_s(s1, 12, 160, C_DIM);
            if (np > 1u) pips(228, 154, pn, np);
        } else band(78);
        for (int k = 0; k < 4; k++) {
            int x = 12 + (k % 2) * 116, y = k < 2 ? 186 : 222;
            char d[2] = {(char)('1' + k), 0};
            text(d, x, y, 11, 12, C_DIM, 0);
            text(b->names[k], x + 14, y, 15, 94, C_FG, 0);
        }
    } else if (now < b->big_until && u->view == FG_VIEW_MIX) {     /* pista elegida en la mezcla: arriba, como los avisos */
        rect(0, 0, 240, 40, C_BG); rect(0, 40, 240, 1, C_LINE);
        scpy(s1, TN[b->sel], sizeof s1);
        text(s1, 12, 25, 13, 100, C_DIM, 0);
        text(fbx_model_name(b, b->sel, b->s.model[b->sel]), 228, 28, 22, 120, C_FG, 1);
    } else if (now < b->big_until) {
        band(96);
        char d[2] = {(char)('1' + b->sel), 0};
        number(d, 10, 226, C_FG);
        micon(66, 190, 32, ME, 1);
        text("PISTA", 108, 174, 13, 120, C_DIM, 0);
        text(fbx_model_name(b, b->sel, b->s.model[b->sel]), 108, 212, 28, 124, C_FG, 0);
    } else if (b->nhw && b->seqmode && nhs) {
        band(40);
        scpy(s1, "LOCK  ·  PASO", sizeof s1);
        for (unsigned k = 0; k < nhs && k < 4; k++) { scat(s1, " ", sizeof s1); cati(s1, hs[k] + 1, sizeof s1); }
        if (nhs == 1 && tr->st[hs[0]].v == 2) scat(s1, "  ·  ACENTO", sizeof s1);
        text(s1, 12, 226, 15, 216, C_FG, 0);
    } else if (now < b->msg_until && u->view == FG_VIEW_MIX) {     /* lo que cambió el sonido (FX, patrón en cola): arriba */
        rect(0, 0, 240, 40, C_BG); rect(0, 40, 240, 1, C_LINE);
        text(b->msg, 12, 25, 13, 216, C_FG, 0);
    }
    if (u->view == FG_VIEW_MIX && !heldb(b, BK_MUTE)) {    /* mezcla: cada pista con el código de SILENCIOS (hueso suena, gris apagada, rojo solo) */
        uint8_t want = b->has_pend ? b->pend : b->mute;
        for (unsigned t = 0; t < 8; t++) {
            int x = (80 + (int)t * 470) / 16, so = (b->solo >> t) & 1u, off = ((want >> t) & 1u) || (b->solo && !so);
            int pend = b->has_pend && (((b->pend ^ b->mute) >> t) & 1u) && ((now >> 8) & 1u);
            char d[2] = {(char)('1' + t), 0};
            if (!pend) rect(x, 201, 23, 24, so ? C_RED : off ? C_LINE : C_FG);
            else { rect(x, 201, 23, 2, C_DIM); rect(x, 223, 23, 2, C_DIM); }
            text(d, x + 7, 219, 13, 20, pend ? C_DIM : so ? C_FG : off ? C_DIM : C_BG, 0);
            if (t == b->sel) rect(x, 229, 23, 3, C_FG);
        }
    }
    int quiet = now >= b->ov.until && now >= b->names_until && now >= b->big_until && !nhs && !b->bdown && !b->down;
    int rest = !chainv && !slotv && u->view == FG_VIEW_VIS && quiet && !b->playing && now - b->idle_ms > 4000u;
    if (quiet && !rest && !b->at_home && !chainv && !slotv && (u->view == FG_VIEW_VIS || u->view == FG_VIEW_MIX)) {   /* la página en la que estás, chiquita (en el visual de HOME, nada) */
        unsigned pn, np;
        if (page_tag(b, s2, sizeof s2, &pn, &np)) {
            int w = text_w(&FG_FONT_S, s2), x = u->view == FG_VIEW_MIX ? 6 : 234 - w - 8, y = u->view == FG_VIEW_MIX ? 4 : 220;
            if (u->view == FG_VIEW_MIX && (b->ubic || now < b->msg_until)) y = 4;   /* (en la mezcla no hay franja de INFO) */
            rect(x, y, w + 8, 17, C_BG);
            number_s(s2, x + 4, y + 13, C_DIM);
        }
    }
    if (rest) {   /* reposo: parado y sin tocar */
        int ry = seqv || fxv ? 176 : 124;                /* (con la secuencia arriba, el reposo va abajo) */
        text("FNTSMG-1", 14, ry, 40, 212, C_FG, 0);
        scpy(s1, "PATRÓN ", sizeof s1); if (b->s.cur < 9) scat(s1, "0", sizeof s1); cati(s1, b->s.cur + 1, sizeof s1);
        if (b->proj_slot) { scat(s1, " · RANURA ", sizeof s1); if (b->proj_slot < 10) scat(s1, "0", sizeof s1); cati(s1, b->proj_slot, sizeof s1); }
        text(s1, 14, ry + 28, 13, 212, C_DIM, 0);
        text("PLAY PARA EMPEZAR", 14, seqv || fxv ? 228 : 222, 11, 212, C_DIM, 0);
    } else if (now < b->msg_until && !chainv && !slotv && u->view == FG_VIEW_VIS) {   /* en la franja de arriba, sin tapar el visual */
        int x0 = fill_lit(b) ? 64 : 6;
        fg_tr(b->msg, s1, sizeof s1);
        rect(x0, 4, text_w(&FG_FONT_S, s1) + 8, 17, C_BG);
        number_s(s1, x0 + 4, 17, C_FG);
    } else if (b->ubic && !chainv && !slotv && u->view == FG_VIEW_VIS) {   /* la franja: patrón · pista · ranura (y la página de pasos) */
        int x0 = fill_lit(b) ? 64 : 6, largo = 0;
        if (!b->info_since) b->info_since = now | 1u;
        if (now - b->info_since < 5000u) {                 /* la primera vez, con sus palabras; luego corta */
            char lg[44];
            scpy(s1, "PATRÓN ", sizeof s1); if (b->s.cur < 9) scat(s1, "0", sizeof s1); cati(s1, b->s.cur + 1, sizeof s1);
            scat(s1, " · PISTA ", sizeof s1); cati(s1, b->sel + 1, sizeof s1);
            if (b->proj_slot) { scat(s1, " · RANURA ", sizeof s1); if (b->proj_slot < 10) scat(s1, "0", sizeof s1); cati(s1, b->proj_slot, sizeof s1); }
            fg_tr(s1, lg, sizeof lg);
            if (text_w(&FG_FONT_S, lg) + 8 <= 240 - x0) { scpy(s1, lg, sizeof s1); largo = 1; }
        }
        if (!largo) {
        s1[0] = 0; scpy(s1, "P", sizeof s1); if (b->s.cur < 9) scat(s1, "0", sizeof s1); cati(s1, b->s.cur + 1, sizeof s1);
        scat(s1, " · ", sizeof s1); cati(s1, b->sel + 1, sizeof s1);
        scat(s1, " · R", sizeof s1);
        if (b->proj_slot) { if (b->proj_slot < 10) scat(s1, "0", sizeof s1); cati(s1, b->proj_slot, sizeof s1); } else scat(s1, "–", sizeof s1);
        if (b->sp) { scat(s1, " · ", sizeof s1); cati(s1, b->sp * 16 + 1, sizeof s1); scat(s1, "–", sizeof s1); cati(s1, b->sp * 16 + 16, sizeof s1); }
        }
        rect(x0, 4, text_w(&FG_FONT_S, s1) + 28, 17, C_BG);
        number_s(s1, x0 + 4, 17, C_DIM);
        micon(x0 + 8 + text_w(&FG_FONT_S, s1), 4, 16, ME, 0);
    }
    if (b->batt_ms && now - b->batt_ms < 4000u && b->batt_low_ms) {   /* la batería: un aviso chico, sin tapar el visual */
        if (b->batt_shown == 2) {                          /* vacía: grande y al centro, que se vea aunque esté tocando */
            rect(0, 72, 240, 96, C_BG); rect(0, 72, 240, 1, C_RED); rect(0, 167, 240, 1, C_RED);
            text("BATERÍA", 120, 113, 26, 224, C_RED, 2);
            text("AGOTADA", 120, 149, 26, 224, C_RED, 2);
        } else { char t[24]; fg_tr("BATERÍA BAJA", t, sizeof t); int w = text_w(&FG_FONT_S, t); rect(200 - w, 4, w + 8, 17, C_BG); number_s(t, 204 - w, 17, C_RED); }
    }
    batt_icon(b);
    if (b->rec) dot(201, 10, 5, C_RED);
    if (!chainv && !slotv && u->view == FG_VIEW_VIS && !(b->batt_ms && now - b->batt_ms < 4000u && b->batt_low_ms)) {
        char t[8]; t[0] = 0; cati(t, b->s.bpm, sizeof t);  /* el tempo, siempre a la vista junto a la batería */
        int w = text_w(&FG_FONT_S, t), xr = b->batt < 500 ? 234 : b->rec ? 193 : 205;
        rect(xr - w - 4, 4, w + 6, 17, C_BG); number_s(t, xr - w, 17, C_DIM);
    }
    if (fill_lit(b)) { rect(8, 8, 50, 22, C_FG); text("FILL", 14, 25, 13, 40, C_BG, 0); }
hash:;
}
/* lo que la lista de dibujos pone en la banda y0: cada banda solo se manda si cambió lo suyo (un ícono que se mueve no
 * reenvía toda la pantalla) */
static uint32_t band_hash(unsigned y0)
{
    uint32_t h = 2166136261u;
    int a = (int)y0, z = (int)y0 + FG_VIS_BAND;
    for (unsigned k = 0; k < nDL; k++) {
        const dcmd_t *d = &DL[k];
        int ya, yb;
        if (d->kind == D_TEXT) { int sz = d->f ? d->f->size : 40; ya = d->y - sz - 2; yb = d->y + sz / 2 + 2; }   /* (la línea base y lo que cuelga) */
        else if (d->kind == D_DOT) { ya = d->y - d->w; yb = d->y + d->w + 1; }
        else { ya = d->y; yb = d->y + d->h; }
        if (yb <= a || ya >= z) continue;
        const uint8_t *q = (const uint8_t *)d;
        for (unsigned i = 0; i < sizeof *d; i++) h = (h ^ q[i]) * 16777619u;
        h = (h ^ k) * 16777619u;
    }
    return h;
}

static uint16_t blend(uint16_t fg, uint16_t bg, unsigned a)    /* a 0..15 */
{
    unsigned r = ((bg >> 11) * (15 - a) + (fg >> 11) * a) / 15, g = (((bg >> 5) & 63) * (15 - a) + ((fg >> 5) & 63) * a) / 15,
             bl = ((bg & 31) * (15 - a) + (fg & 31) * a) / 15;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
static inline uint16_t swp(uint16_t c) { return (uint16_t)(c >> 8 | c << 8); }

static void draw_text(const dcmd_t *d, unsigned y0, uint16_t *px)
{
    const fg_font_t *f = d->f;
    int x = d->x;
    if (d->align) x -= d->align == 2 ? text_w(f, d->s) / 2 : text_w(f, d->s);   /* (2: centrado) */
    const char *s = d->s;
    while (*s) {
        const fg_glyph_t *g = glyph(f, utf8(&s));
        if (!g) { x += f->size / 3; continue; }
        int gx = x + g->x, gy = d->y + g->y, stride = (g->w + 1) / 2;
        for (int yy = 0; yy < g->h; yy++) {
            int py = gy + yy - (int)y0;
            if (py < 0 || py >= FG_VIS_BAND) continue;
            const uint8_t *row = f->bits + g->off + (uint32_t)yy * (uint32_t)stride;
            for (int xx = 0; xx < g->w; xx++) {
                int pxx = gx + xx;
                if (pxx < 0 || pxx >= 240) continue;
                unsigned a = (row[xx >> 1] >> ((xx & 1) ? 0 : 4)) & 15u;
                if (!a) continue;
                uint16_t *o = &px[py * 240 + pxx];
                *o = swp(a == 15 ? d->col : blend(d->col, swp(*o), a));
            }
        }
        x += adv(f, g);
    }
}

int fg_box_band(fg_box_t *b, unsigned y0, uint16_t *px)
{
    uint8_t bits[FG_VIS_BAND * 30];
    fg_vis_band(&b->vis, y0, FG_VIS_BAND, bits);
    /* ¿cambió? los bits del visual y los textos del cuadro; si no, ni se convierte */
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < sizeof bits; i++) h = (h ^ bits[i]) * 16777619u;
    h ^= band_hash(y0) * 0x9E3779B1u;
    unsigned bi = y0 / FG_VIS_BAND;
    if (bi < 16 && b->band_sum[bi] == h) return 0;
    if (bi < 16) b->band_sum[bi] = h;
    const uint16_t fg = swp(C_FG), bg = swp(C_BG);
    for (unsigned y = 0; y < FG_VIS_BAND; y++) {                /* (el visual es de 240×240: 30 bytes por fila) */
        uint16_t *o = px + y * 240;
        const uint8_t *r = bits + y * 30u;
        for (unsigned xb = 0; xb < 30u; xb++, o += 8) {
            unsigned v = r[xb];
            o[0] = v & 0x80u ? fg : bg; o[1] = v & 0x40u ? fg : bg; o[2] = v & 0x20u ? fg : bg; o[3] = v & 0x10u ? fg : bg;
            o[4] = v & 0x08u ? fg : bg; o[5] = v & 0x04u ? fg : bg; o[6] = v & 0x02u ? fg : bg; o[7] = v & 0x01u ? fg : bg;
        }
    }
    for (unsigned k = 0; k < nDL; k++) {
        const dcmd_t *d = &DL[k];
        if (d->kind == D_RECT) {
            int ya = d->y > (int)y0 ? d->y : (int)y0, yb = d->y + d->h < (int)y0 + FG_VIS_BAND ? d->y + d->h : (int)y0 + FG_VIS_BAND;
            uint16_t c = swp(d->col);
            for (int y = ya; y < yb; y++) for (int x = d->x; x < d->x + d->w && x < 240; x++) if (x >= 0) px[(y - (int)y0) * 240 + x] = c;
        } else if (d->kind == D_TEXT) draw_text(d, y0, px);
        else if (d->kind == D_ICON) draw_icon(d, y0, px);
        else if (d->kind == D_CURVE) draw_curve(d, y0, px);
        else if (d->kind == D_RRECT) {                     /* (cada renglón se mete lo que pide la esquina) */
            int ya = d->y > (int)y0 ? d->y : (int)y0, yb = d->y + d->h < (int)y0 + FG_VIS_BAND ? d->y + d->h : (int)y0 + FG_VIS_BAND, r = d->align;
            uint16_t c = swp(d->col);
            for (int y = ya; y < yb; y++) {
                int dy = y < d->y + r ? d->y + r - y : y > d->y + d->h - 1 - r ? y - (d->y + d->h - 1 - r) : 0, in = 0;
                if (dy) while (in < r && (r - in - 1) * (r - in - 1) + dy * dy > r * r) in++;
                for (int x = d->x + in; x < d->x + d->w - in && x < 240; x++) if (x >= 0) px[(y - (int)y0) * 240 + x] = c;
            }
        } else {
            uint16_t c = swp(d->col);
            for (int y = d->y - d->w; y <= d->y + d->w; y++) {
                int py = y - (int)y0;
                if (py < 0 || py >= FG_VIS_BAND) continue;
                for (int x = d->x - d->w; x <= d->x + d->w; x++) if ((x - d->x) * (x - d->x) + (y - d->y) * (y - d->y) <= d->w * d->w) px[py * 240 + x] = c;
            }
        }
    }
    return 1;
}
