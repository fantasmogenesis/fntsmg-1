// Qué hace cada perilla en cada página (lo mismo que target() y tfmt() de fg_box.c, con la numeración v7 del
// PROTOCOLO): nombre, rango, dónde vive en el proyecto y cómo se lee el valor. Lo usan la interfaz y el aparato de
// demostración, así los dos mueven los mismos bytes. Con el aparato conectado, los nombres de META reemplazan a éstos.
import D from './meta-datos.js';
import { F, off, NS, NM, E_N, DEFMAP, motorDe, lugarDe } from './proyecto.js';
import { PAG } from './proto.js';

/* el catálogo (ENG[] de fg_box.c, formato 10): el número de cada motor no cambia nunca; va en el proyecto (el motor de
   cada lugar) y en el banco v4. Cualquier motor puede ir en cualquier pista; lo que cambia con él es su papel */
export const MOTORES = D.motores;
export const E_SAMPLE = D.motores.findIndex(x => x.familia == null);
const idDe = n => D.motores.findIndex(x => x.nombre === n);
const E_FM = idDe('FM'), E_SH = idDe('SH'), E_GOTA = idDe('GOTA');
export const E_DUB = idDe('DUB');
export const esSinte = t => t >= 4;
/* la familia de un motor (0..3 la percusión, 4 sinte): la de la primera pista de fábrica que lo tiene; SAMPLE, la de su pista */
export const familiaDe = (t, id) => id === E_SAMPLE || !D.motores[id] ? Math.min(t, 4) : D.motores[id].familia;
/* el papel (is_rel e is_synth de fg_box.c). esRel: NOTA en semitonos, sostiene la tecla y su envolvente tiene SOSTÉN.
   tocaNotas: teclado cromático y ARP (esRel o SAMPLE, en cualquier pista); si no, es de golpe y su ARP es NOTE REPEAT */
export const esRel = (t, id) => id === E_SAMPLE ? t >= 4 : !!D.motores[id]?.rel;
export const tocaNotas = (t, id) => esRel(t, id) || id === E_SAMPLE;
/* las perillas con que llega a un lugar (INICIAL); SAMPLE trae las de la clase de la pista */
export const fabrica = (t, id) => id === E_SAMPLE ? D.motores[id].fabrica[Math.min(t, 4)] : D.motores[id].fabrica;
/* dónde vive el motor en el mapa de fábrica, buscando desde la pista t (home_of): su dibujo y el modelo que manda el espejo */
export function casaDe(t, id) {
  for (let k = 0; k < 8; k++) { const h = (t + k) % 8, m = DEFMAP[h].indexOf(id); if (m >= 0) return [h, m]; }
  return [t, 0];
}
/* los motores que ALGO recorre en la pista t, en el orden del aparato (algo_list): primero los de su familia (con SAMPLE
   al final), después bombo, caja, metal, perc y sinte; cada uno una vez. 26 por pista. todos = false: solo su familia,
   como hasta la 0.10.3, donde cada pista tenía sus lugares */
export function motoresDePista(t, todos = true) {
  const f0 = Math.min(t, 4), o = [...D.familias[f0]];
  if (todos) for (let f = 0; f < 5; f++) if (f !== f0) for (const id of D.familias[f]) if (id !== E_SAMPLE && !o.includes(id)) o.push(id);
  return o;
}
/* el motor que suena en la pista t (un lugar vacío: el primero de la pista, como eid) */
export const motorActual = (pr, t, m = pr.song[F.model + t]) => { const id = motorDe(pr.song, t, m); return id < E_N ? id : DEFMAP[t][0]; };
/* rev. 2: AFINACIÓN es la 0 (en los sintes, la nota) y SAMPLE la 1; la 8.ª de p es NIVEL y la 8.ª de EDIT es AZAR (azar[]) */
const SAMPLE_K = ['AFINACIÓN', 'SAMPLE', 'PUNTO INICIO', 'CAÍDA', 'FILTRO', 'DEGRADAR', 'MODO', 'AZAR'];
/* dónde empieza cada banco en la perilla SAMPLE: BOMBOS 0–23, SNARES 24–47, TEXTURAS 48–95, TUYOS 96–127 */
export const LUGAR0 = [0, 24, 48, 96];
export const BANCOS = ['BOMBOS', 'SNARES', 'TEXTURAS', 'TUYOS'];
/* el banco de un lugar de la perilla SAMPLE: es lo que dice la perilla en vez de «SAMPLE» */
export const bancoDe = v => BANCOS[LUGAR0.filter(l => l <= v).length - 1];
const NOTAS = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const FMR = ['×.5', '×1', '×1.41', '×2', '×2.76', '×3', '×3.5', '×5.19', '×7.13'];
const SHF = ['PLUCK', 'BAJO', 'LEAD', 'PAD'];
const DT = ['1/32', '1/16', '3/32', '1/8', '3/16', '1/4', '3/8', '1/2'];
const ARPM = ['ARRIBA', 'ABAJO', 'SUBE Y BAJA', 'AL AZAR', 'COMO TOCAS'], ARPV = ['1/32', '1/16', '1/8', '1/4', '1/16 TRESILLO', '1/8 TRESILLO'];
const GRI = ['1/8', '1/16', '1/32', '1/8 TRESILLO', '1/16 TRESILLO', '1/32 TRESILLO'], GPI = ['TODAS', 'SIN BOMBO', 'BATERÍA', 'SINTES'];
const RELOJ = ['NO', 'ENTRA', 'SALE', 'ENTRA Y SALE'], NOTASCC = ['NO', 'ENTRAN', 'SALEN', 'LAS DOS'], IDIOMAS = ['ESPAÑOL', 'ENGLISH', 'PORTUGUÊS'];
const cl = (v, a, b) => v < a ? a : v > b ? b : v;
const sg = v => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(v);
/* un filtro de dos lados (fmt_side): ABIERTO entre lo y hi, y de 0 a 100 hacia cada lado */
const lado = (v, lo, hi, a = 'GRAVES ', z = 'AGUDOS ') => v >= lo && v <= hi ? 'ABIERTO'
  : v < lo ? a + Math.floor(((lo - v) * 200 + lo) / (2 * lo)) : z + Math.floor(((v - hi) * 200 + (127 - hi)) / (2 * (127 - hi)));
/* los tiempos de la envolvente (fg_adsr_ms): 0 a 8.2 s en escala exponencial */
const ms = v => { if (!v) return 0; const x = Math.floor(Math.min(v, 126) * 13 * 65536 / 126) / 65536; return Math.round(2 ** x); };
const fmtMs = n => n < 1000 ? n + ' MS' : Math.floor(n / 1000) + '.' + Math.floor(n % 1000 / 100) + ' S';

/* lo que el aparato contesta con META: aquí empieza con la tabla local y se pisa con lo que llegue */
export const meta = {
  pistas: [...D.pistas],
  nombres: D.motores.map(x => x.nombre),           /* por número de motor (META 1 los manda junto a cada lugar) */
  familias: [...D.familiaNombres],
  cualquiera: true,                                /* formato 10: ALGO elige por número de motor, cualquiera en cualquier pista */
  lugaresViejos: 0,                                /* un 0.9 (formato 7 u 8): ALGO recorre los primeros lugares de la pista */
  condiciones: [...D.condiciones], escalas: [...D.escalas], formas: [...D.formas], performance: [...D.performance],
  samples: D.samples.map((l, b) => l.map((nombre, i) => ({ lugar: LUGAR0[b] + i, nombre }))).concat([[]]),   /* por banco: {lugar, nombre} */
  perillasDe: {},                                  /* 't,motor' -> 8 nombres, de META tipo 2 */
  rangosDe: {},                                    /* 't,motor' -> 8 [mínimo, máximo] */
};
export const nombreMotor = id => meta.nombres[id] || '–';
export function perillasMotor(t, id) {
  const k = meta.perillasDe[t + ',' + id];
  if (k) return k;
  if (id === E_SAMPLE || !D.motores[id]) return SAMPLE_K;
  return [...D.motores[id].perillas, 'AZAR'];
}
export function presets(t, id) {
  if (id === E_SAMPLE) return [];               /* (los de MUESTRA se convierten en el aparato: META 4) */
  return D.motores[id]?.presets || [];
}
/* los motores que se pueden elegir en la pista t, en el orden del aparato: [motor, nombre] */
export function motoresEnOrden(t) {
  const l = meta.lugaresViejos ? DEFMAP[t].slice(0, t < 4 ? meta.lugaresViejos : 9).filter(id => id < E_N) : motoresDePista(t, meta.cualquiera);
  return l.filter(id => D.motores[id].sale == null).map(id => [id, nombreMotor(id)]);
}
/* rev. 8: APLAUSO, CUERDAS y TEXTURA salieron; el aparato cambia cada uno por su reemplazo (model_ok) */
export function reemplazo(s, t, m) {
  const id = motorDe(s, t, m), r = D.motores[id]?.sale;
  if (r == null) return m;
  const l = lugarDe(s, t, r); return l >= 0 ? l : lugarDe(s, t, motoresDePista(t, false)[0]);
}
/* el motor id entra al lugar m de la pista t: si ahí había otro, con sus perillas de fábrica y sin EDITADO */
export function ponerMotor(pr, t, m, id) {
  const s = pr.song;
  if (s[off.eng(t, m)] !== id) {
    s[off.eng(t, m)] = id;
    s.set(fabrica(t, id), off.p(t, m, 0));
    const he = F.has_edited + 2 * t, b = (s[he] | s[he + 1] << 8) & ~(1 << m);
    s[he] = b & 255; s[he + 1] = b >> 8;
  }
  s[F.model + t] = m;
}
/* el lugar de la pista t para el motor id (take_slot): el que ya lo tiene; si no, uno vacío; si no, uno que ningún patrón
   use (primero uno con sus perillas de fábrica, luego uno editado). -1: los 16 lugares los usan los patrones (PISTA LLENA) */
export function tomarLugar(pr, t, id) {
  const s = pr.song, l = lugarDe(s, t, id);
  if (l >= 0) return l;
  let use = 1 << s[F.model + t] % NM, best = -1, lvl = 3;
  pr.kits.forEach((k, p) => { if (p !== s[F.cur] % 16) use |= 1 << k[t] % NM; });
  const ed = s[F.has_edited + 2 * t] | s[F.has_edited + 2 * t + 1] << 8;
  for (let m = 0; m < NM; m++) {
    const e = s[off.eng(t, m)], f = e < E_N ? fabrica(t, e) : null;
    const n = e >= E_N ? 0 : use >> m & 1 ? 3 : ed >> m & 1 || f.some((v, i) => s[off.p(t, m, i)] !== v) ? 2 : 1;
    if (n < lvl) { lvl = n; best = m; }
  }
  return best;
}
export const todosLosSamples = () => meta.samples.flat();
/* el sample de un lugar; si está vacío, el más cercano hacia abajo (como el aparato), si no hacia arriba */
export function sampleEn(v) { const l = todosLosSamples().sort((a, b) => a.lugar - b.lugar); return [...l].reverse().find(x => x.lugar <= v) || l[0] || null; }
export function rangoMotor(t, id, i) { const r = meta.rangosDe[t + ',' + id]?.[i]; if (r) return r; return id === E_SAMPLE && i === 0 && !esRel(t, id) ? [40, 88] : [0, 127]; }

export function nota(v) { const m = 24 + (v * 61 >> 7); return NOTAS[m % 12] + (Math.floor(m / 12) - 1); }
/* la ESCALA de GLO (fg_seq.c FG_SCALE_I) y la nota que suena: con NOTA BASE, TRANSPONER y la escala, como el aparato */
const ESC = [[0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11], [0, 2, 3, 5, 7, 8, 10], [0, 2, 4, 5, 7, 9, 11], [0, 2, 3, 5, 7, 9, 10],
             [0, 1, 3, 5, 7, 8, 10], [0, 3, 5, 7, 10], [0, 2, 4, 7, 9], [0, 1, 4, 5, 7, 8, 11]];
export function acomoda(sc, root, s) {
  sc &= 7; if (!sc) return s;
  const d = ((s - root) % 12 + 12) % 12; let best = 0, bd = 99;
  for (const c of [...ESC[sc], 12]) { const e = Math.abs(c - d); if (e < bd) { bd = e; best = c; } }
  return s - d + best;
}
function notaQueSuena(pr, t, v) {
  const tp = (pr.song[F.transp] << 24) >> 24, root = (tp % 12 + 12) % 12;
  let x = acomoda(pr.song[F.scale], root, Math.min(60, Math.max(0, (v * 61 >> 7) + tp + pr.song[off.scl2(t, 1)] - 64)));
  x = x > 60 ? x - 12 : x < 0 ? x + 12 : x;
  return NOTAS[(24 + x) % 12] + (Math.floor((24 + x) / 12) - 1);
}
/* el valor de una perilla del motor, como lo escribe la pantalla (rel: un lock de NOTA, 64 = sin mover) */
export function fmtMotor(t, id, i, v, rel = false, pr = null) {
  if (i === 7) return String(v);                  /* NIVEL (un lock de la 8.ª); el AZAR de EDIT tiene su propio texto */
  const st = v => v === 64 ? '0 ST' : sg(v - 64) + ' ST';
  if (esRel(t, id) && i === 0) return rel ? st(v) : pr ? notaQueSuena(pr, t, v) : nota(v);   /* (SAMPLE en un sinte también: la nota) */
  if (id === E_SAMPLE) {
    if (i === 0) return st(v);
    if (i === 1) { const x = sampleEn(v); return x ? x.nombre : 'NO HAY'; }
    if (i === 2) return (v * 100 >> 7) + '%';
    if (i === 3 && v >= 120) return 'COMPLETO';
    if (i === 4) return lado(v, 63, 65);
    if (i === 5) return v ? String(v) : 'CERO';
    if (i === 6) return v <= 42 ? 'GOLPE' : v <= 85 ? 'LAZO' : 'REVERSA';
    return String(v);
  }
  if (id === E_FM && i === 1) return FMR[v * 9 >> 7];
  if (id === E_SH && i === 6) return SHF[v * 4 >> 7];
  if (id === E_GOTA && i === 1) return v < 60 ? 'CAE' : v > 68 ? 'SUBE' : 'QUIETA';
  return String(v);
}
/* (ds: la pista que manda el SIDECHAIN, duck_src; su perilla SIDECHAIN dice «(MANDA)») */
const fmtMix = (t, i, v, ds = 0) => {
  if (i === 1) return v < 60 ? 'IZQ ' + (64 - v) : v > 68 ? 'DER ' + (v - 64) : 'CENTRO';
  if (i === 4) return lado(v, 64, 64);
  if (i > 4) return i === 7 && t === ds ? '(MANDA)' : v ? String(v) : 'CERO';
  return String(v);
};
const fmtFx = (i, v) => i === 0 ? DT[v * 8 >> 7] : i === 5 ? lado(v, 61, 67) : String(v);
/* EDIT pág. 3: ATAQUE, CAÍDA, SOSTÉN, SALIDA (en la percusión solo las dos primeras) */
const ENVL = ['ATAQUE', 'CAÍDA', 'SOSTÉN', 'SALIDA'];
const fmtEnv = (k, v) => k === 2 ? (v * 100 / 127 | 0) + '%' : k === 1 && v >= 127 ? 'SIN CAÍDA' : k === 3 && v >= 127 ? 'LA DEL MOTOR' : fmtMs(ms(k === 0 ? v : v || 1));
/* EDIT pág. 4, solo con DUB: TOCAR. VELOCIDAD son ms en el rasgueo y la división en ARPEGIO y PULSO; PATRÓN, el ritmo del
   PULSO o el sentido del ARPEGIO (las listas, de fg_box.c: TOCA_MO, TOCA_IN, TOCA_PU; DV y AR viven dentro de tfmt) */
const TOCAL = ['MODO', 'VELOCIDAD', 'PATRÓN', 'INVERSIÓN'], TOCAMA = [D.toca.modos.length - 1, 127, D.toca.pulsos.length - 1, D.toca.inversiones.length - 1];
const TOCA_DV = ['1/8', '1/16', '1/16 T', '1/32'], TOCA_AR = ['SUBE', 'BAJA', 'SUBE Y BAJA', 'AZAR'], T_ARPEGIO = 4, T_PULSO = 5;
const fmtToca = (k, v, md) => k === 0 ? D.toca.modos[cl(v, 0, TOCAMA[0])] : k === 3 ? D.toca.inversiones[cl(v, 0, TOCAMA[3])]
  : k === 1 ? (md === T_ARPEGIO || md === T_PULSO ? TOCA_DV[v >> 5] : md >= 1 && md <= 3 ? (v * 120 / 127 | 0) + ' MS' : 'SOLO RASGUEO, ARPEGIO Y PULSO')
  : md === T_PULSO ? D.toca.pulsos[cl(v, 0, TOCAMA[2])] : md === T_ARPEGIO ? TOCA_AR[cl(v, 0, 3)] : 'SOLO PULSO Y ARPEGIO';
/* FX pág. 3: el gate */
const GATEL = ['GATE', 'RITMO', 'PROFUNDIDAD', 'PISTAS'], GATEMA = [16, 5, 127, 3];
const fmtGate = (k, v) => k === 0 ? (v ? 'PATRÓN ' + v : 'NO') : k === 1 ? GRI[cl(v, 0, 5)] : k === 2 ? (v * 100 / 127 | 0) + '%' : GPI[cl(v, 0, 3)];
const hz = v => (0.05 * 2 ** (v * 9 / 127)).toFixed(2) + ' HZ';

/* pista actual del patrón que suena */
const trk = (pr, t) => pr.pats[pr.song[F.cur] % 16][t];
const byte = (o, mi = 0, ma = 127, fmt = String) => ({ min: mi, max: ma, get: pr => pr.song[o], set: (pr, v) => { pr.song[o] = v; }, fmt });
const sbyte = (o, mi, ma, fmt) => ({ min: mi, max: ma, get: pr => { const v = pr.song[o]; return v > 127 ? v - 256 : v; }, set: (pr, v) => { pr.song[o] = v & 255; }, fmt });

/* la perilla k (0..3) de la página pag, subpágina sub, con la pista t elegida; k = 4 ALGO (el motor, por su número), 5 PRESET.
   siDe(pr): la perilla existe con el motor que suena (las que dependen de su papel); resolver() da null si no */
export function objetivo(t, pag, sub, k, ajustes = { idioma: 0 }) {
  let g = null;
  const S = s => s;
  switch (pag) {
    case PAG.EDIT: {
      if (k === 4) return { nombre: 'MOTOR', min: 0, max: E_N - 1, get: pr => motorActual(pr, t),
        set: (pr, id) => { const m = tomarLugar(pr, t, id); if (m >= 0) ponerMotor(pr, t, m, id); }, fmt: nombreMotor };
      if (k === 5) return { nombre: 'PRESET', min: 0, max: 127, accion: true, get: () => 0, set: (pr, v) => { const m = pr.song[F.model + t], l = presets(t, motorActual(pr, t))[v]; if (l) l.p.forEach((x, i) => pr.song[off.p(t, m, i)] = x); }, fmt: v => '' + v };
      if (sub === 3) {                              /* (la división cae en el centro de la suya, como en el aparato) */
        const md = pr => pr.song[off.toca(t, 0)], o = off.toca(t, k);
        return { nombre: TOCAL[k], ...byte(o, 0, TOCAMA[k]), set: (pr, v) => { pr.song[o] = k === 1 && (md(pr) === T_ARPEGIO || md(pr) === T_PULSO) ? (v >> 5) * 32 + 16 : v; },
          fmt: v => fmtToca(k, v, 0), fmtDe: pr => v => fmtToca(k, v, md(pr)), siDe: pr => motorActual(pr, t) === E_DUB,
          ...(k === 2 ? { rangoDe: pr => [0, md(pr) === T_ARPEGIO ? TOCA_AR.length - 1 : TOCAMA[k]] } : {}) };   /* (en ARPEGIO solo hay sus sentidos) */
      }
      if (sub === 2)                                /* (un motor de golpe no tiene nota que se suelte: sin SOSTÉN ni SALIDA) */
        return { nombre: ENVL[k], ...byte(off.env(t, k)), fmt: v => fmtEnv(k, v), ...(k >= 2 ? { siDe: pr => esRel(t, motorActual(pr, t)) } : {}) };
      const i = sub * 4 + k;
      if (i === 7) return { nombre: 'AZAR', ...byte(F.azar + t), fmt: v => v ? String(v) : 'CERO' };
      g = { nombre: null, i, min: 0, max: 127, rangoDe: pr => rangoMotor(t, motorActual(pr, t), i),
        get: pr => pr.song[off.p(t, pr.song[F.model + t], i)], set: (pr, v) => { pr.song[off.p(t, pr.song[F.model + t], i)] = v; } };
      g.nombreDe = pr => { const id = motorActual(pr, t), n = perillasMotor(t, id)[i]; return id === E_SAMPLE && i === 1 && (n === 'SAMPLE' || BANCOS.includes(n)) ? bancoDe(g.get(pr)) : n; };
      g.fmtDe = pr => v => fmtMotor(t, motorActual(pr, t), i, v, false, pr);
      return g;
    }
    case PAG.ENV: {
      const L = sub ? ['FILTRO', 'ANCHO', 'SATURACIÓN', 'SIDECHAIN'] : D.mezcla;
      return { nombre: L[k], ...byte(sub ? off.mix2(t, k) : off.mix(t, k)), fmt: v => fmtMix(t, sub * 4 + k, v), fmtDe: pr => v => fmtMix(t, sub * 4 + k, v, pr.song[F.duck_src]) };
    }
    case PAG.FX: {
      if (sub === 3) return null;                  /* pág. 4: TECLAS, TOQUE y los pads son del aparato, no del proyecto */
      if (sub === 4) return null;                  /* pág. 5 LUGARES: se elige con las blancas en el aparato (la canción lo trae en F.fxsel) */
      if (sub === 2) return { nombre: GATEL[k], global: true, ...byte(F.gate + k, 0, GATEMA[k]), fmt: v => fmtGate(k, v) };
      const i = D.fxPagina[sub & 1][k]; return { nombre: D.fx[i], global: true, ...byte(F.fx + i), fmt: v => fmtFx(i, v) }; }
    case PAG.SCL:
      if (sub) {
        const L = ['DESPLAZAR', 'TRANSPONER', 'HUMANIZAR', 'DENSIDAD'], MI = [-64, 40, 0, 0], MA = [64, 88, 127, 127];
        if (k === 0) return { nombre: L[0], min: MI[0], max: MA[0], accion: true, get: () => 0,
          set: (pr, v) => { const tr = trk(pr, t), n = tr.len, a = tr.st.slice(0, n); for (let s = 0; s < n; s++) tr.st[((s + v) % n + n) % n] = a[s]; }, fmt: () => '← GIRA →' };
        return { nombre: L[k], min: MI[k], max: MA[k], ...{ get: pr => pr.song[off.scl2(t, k)], set: (pr, v) => { pr.song[off.scl2(t, k)] = v; } },
          fmt: k === 1 ? v => v === 64 ? 'CERO' : sg(v - 64) + (esSinte(t) ? ' ST' : '') : k === 2 ? v => v ? String(v) : 'CERO' : v => v >= 127 ? 'TODOS' : (v * 100 / 127 | 0) + '%',
          ...(k === 1 ? { fmtDe: pr => v => v === 64 ? 'CERO' : sg(v - 64) + (esRel(t, motorActual(pr, t)) || motorActual(pr, t) === E_SAMPLE ? ' ST' : '') } : {}) };
      } else {
        const L = ['PASOS', 'VELOCIDAD', 'EUCLÍDEO', 'GIRAR'];
        if (k === 0) return { nombre: L[0], min: 1, max: NS, get: pr => trk(pr, t).len, set: (pr, v) => { trk(pr, t).len = v; }, fmt: v => v + ' PASOS' };
        if (k === 1) return { nombre: L[1], min: 0, max: 2, get: pr => trk(pr, t).spd, set: (pr, v) => { trk(pr, t).spd = v; }, fmt: v => ['½', '1', '2'][v] + '×' };
        const cur = pr => pr.song[F.cur] % 16;
        return { nombre: L[k], min: 0, max: k === 2 ? 32 : 31, get: pr => pr.song[off.eu(cur(pr), t, k - 2)], set: (pr, v) => { pr.song[off.eu(cur(pr), t, k - 2)] = v; euclides(pr, t); },
          fmt: k === 2 ? v => v ? v + ' DE ?' : 'A MANO' : v => '+' + v, fmtDe: k === 2 ? pr => v => v ? v + ' DE ' + trk(pr, t).len : 'A MANO' : undefined };
      }
    case PAG.LFO: {
      const MA = [6, 127, 127, 4], o = sub ? off.lfo2(t, k) : off.lfo(t, k);
      const L = ['DESTINO', 'VELOCIDAD', 'PROFUNDIDAD', 'FORMA'].map(x => sub ? x + ' 2' : x);
      g = { nombre: L[k], ...byte(o, 0, MA[k]) };
      if (k === 0) { g.fmtDe = pr => v => perillasMotor(t, motorActual(pr, t))[v]; g.fmt = String; }
      else g.fmt = k === 1 ? hz : k === 3 ? v => D.formas[cl(v, 0, 4)] : String;
      return g;
    }
    case PAG.GLO:
      if (!sub) {
        if (k === 0) return { nombre: 'TEMPO', global: true, ...byte(F.bpm, 60, 200), fmt: v => v + ' BPM' };
        if (k === 1) return { nombre: 'SWING', global: true, ...byte(F.swing, 0, 75), fmt: v => v + '%' };
        if (k === 2) return { nombre: 'NOTA BASE', global: true, ...sbyte(F.transp, -12, 12), fmt: v => NOTAS[(v % 12 + 12) % 12] + ' (' + sg(v) + ' ST)' };   /* (la tónica de la ESCALA y cuánto transpone) */
        return { nombre: 'ESCALA', global: true, ...byte(F.scale, 0, 7), fmt: v => D.escalas[cl(v, 0, 7)] };
      }
      if (sub === 3) {                             /* pág. 4 (formato 10): la pista que agacha a las demás; 8 = NINGUNA (duck_src 255). El metrónomo es del aparato */
        if (k) return null;
        return { nombre: 'SIDECHAIN', global: true, min: 0, max: 8, get: pr => Math.min(pr.song[F.duck_src], 8), set: (pr, v) => { pr.song[F.duck_src] = v < 8 ? v : 255; },
          fmt: v => v < 8 ? meta.pistas[v] : 'NINGUNA', siDe: pr => pr.ver >= 10 };
      }
      if (k === 0) return { nombre: 'MUTES', global: true, ...byte(F.muteq, 0, 1), fmt: v => v ? 'AL COMPÁS' : 'AL INSTANTE' };
      if (k === 1) return { nombre: 'RELOJ', global: true, ...byte(F.reloj, 0, 3), fmt: v => RELOJ[cl(v, 0, 3)] };
      if (k === 2) return { nombre: 'IDIOMA', global: true, ajuste: true, min: 0, max: 2, get: () => ajustes.idioma, set: (pr, v) => { ajustes.idioma = v; }, fmt: v => IDIOMAS[v] };
      return { nombre: 'MIDI', global: true, ...byte(F.mnotes, 0, 3), fmt: v => NOTASCC[cl(v, 0, 3)] };
    case PAG.CADENA: {
      const r = t;
      if (k === 0) return { nombre: 'PATRÓN', global: true, min: 0, max: 16, get: pr => { const v = pr.song[F.crow + r]; return v === 255 ? 0 : v + 1; }, set: (pr, v) => { pr.song[F.crow + r] = v ? v - 1 : 255; }, fmt: v => v ? 'PATRÓN ' + v : '– VACÍA' };
      if (k === 1) return { nombre: 'VECES', global: true, ...byte(F.crep + r, 1, 16), fmt: v => '×' + v };
      if (k === 3) return { nombre: 'CADENA', global: true, ...byte(F.chain_on, 0, 1), fmt: v => v ? 'SÍ' : 'NO' };
      return null;
    }
    case PAG.ARP: {
      /* el papel del motor decide la página: notas (sinte o SAMPLE) tiene el ARP; un golpe, NOTE REPEAT (MODO es SÍ o NO y
         sin octavas: repite las teclas como se tocan). Las pistas 1–4 tienen ARP desde el formato 10 */
      const hay = pr => t >= 4 || pr.ver >= 10, nr = pr => !tocaNotas(t, motorActual(pr, t));
      if (sub) {                                   /* 0.10: DURACIÓN, REPETIR, PROBABILIDAD, ACENTO (arp2) */
        const MA = [127, 3, 100, 3], L = ['DURACIÓN', 'REPETIR', '% AZAR', 'ACENTO'];
        return { nombre: L[k], ...byte(off.arp2(t, k), 0, MA[k]), siDe: hay,
          fmt: k === 0 ? v => (v === 64 ? 100 : 12 + (v * 176 / 127 | 0)) + '%' : k === 1 ? v => '×' + (v + 1) : k === 2 ? v => v + '%' : v => v ? 'CADA ' + (v + 1) : 'NO' };
      }
      if (k === 0) {
        /* en 0.10 MODO 0 es NO (el arpegiador apagado) y 1..5 los modos; en el proyecto siguen arp[t][0] 0..4 y el bit de arp_on */
        const v8 = pr => pr.ver >= 8;
        return { nombre: 'MODO', min: 0, max: 5, siDe: hay, nombreDe: pr => nr(pr) ? 'REPETIR NOTA' : 'MODO', rangoDe: pr => nr(pr) ? [0, 1] : v8(pr) ? [0, 5] : [0, 4],
          get: pr => v8(pr) ? (pr.song[F.arp_on] >> t & 1 ? pr.song[off.arp(t, 0)] + 1 : 0) : pr.song[off.arp(t, 0)],
          set: (pr, v) => { if (!v8(pr)) { pr.song[off.arp(t, 0)] = v; return; } if (v) { pr.song[off.arp(t, 0)] = v - 1; pr.song[F.arp_on] |= 1 << t; } else pr.song[F.arp_on] &= ~(1 << t); },
          fmtDe: pr => v => nr(pr) ? (v ? 'SÍ' : 'NO') : v8(pr) ? (v ? ARPM[v - 1] : 'NO') : ARPM[v], fmt: v => ARPM[v] };
      }
      const MA = [4, 5, 2, 1], L = ['MODO', 'RITMO', 'OCTAVAS', 'SOSTENIDO'];
      return { nombre: L[k], ...byte(off.arp(t, k), 0, MA[k]), siDe: k === 2 ? pr => hay(pr) && !nr(pr) : hay,
        fmt: k === 1 ? v => ARPV[v] : k === 2 ? v => (v + 1) + (v ? ' OCTAVAS' : ' OCTAVA') : v => v ? 'SÍ' : 'NO' };
    }
  }
  return S(g);
}
/* los nombres y textos de una perilla ya resueltos contra el proyecto */
export function resolver(g, pr) {
  if (!g || (g.siDe && !g.siDe(pr))) return null;
  const r = g.rangoDe?.(pr);
  return { ...g, nombre: g.nombreDe ? g.nombreDe(pr) : g.nombre, fmt: g.fmtDe ? g.fmtDe(pr) : g.fmt, ...(r ? { min: r[0], max: r[1] } : {}) };
}

/* EUCLÍDEO > 0: los pasos los reparte Bjorklund (como el aparato: los locks de los pasos que quedan se respetan) */
export function euclides(pr, t) {
  const p = pr.song[F.cur] % 16, n = pr.song[off.eu(p, t, 0)], rot = pr.song[off.eu(p, t, 1)], tr = pr.pats[p][t];
  if (!n) return;
  const L = tr.len;
  const k = Math.min(n, L);
  for (let i = 0; i < L; i++) { const s = tr.st[(i + rot) % L]; s.v = (i * k) % L < k ? (s.v || 1) : 0; }
}

/* qué guarda cada lock de un paso: 0..7 perillas del motor, 8..11 mezcla */
/* (v12) con DUB el lock 7 de 128 o más es TOCAR del paso: 128 + MODO × 8 + INVERSIÓN; un 7 es «el de la pista» */
const tocaLk = (i, v) => i === 7 && v >= 128 && v !== 255;
export function nombreLock(pr, t, i, v) { return tocaLk(i, v) ? 'TOCAR' : i === 7 ? 'NIVEL' : i < 8 ? perillasMotor(t, motorActual(pr, t))[i] : D.mezcla[i - 8]; }
/* (un motor relativo guarda la NOTA como semitonos sobre la de la perilla: 64 = sin mover) */
export function fmtLock(pr, t, i, v) {
  if (tocaLk(i, v)) { const m = (v - 128) >> 3 & 15, n = (v - 128) & 7; return (m === 7 ? 'PISTA' : D.toca.modos[m] ?? m) + ' · ' + (n === 7 ? 'PISTA' : D.toca.inversiones[n] ?? n); }
  const id = motorActual(pr, t); return i < 8 ? fmtMotor(t, id, i, v, esRel(t, id) && i === 0) : fmtMix(t, i - 8, v, pr.song[F.duck_src]); }
export function baseLock(pr, t, i) { return i < 8 ? (esRel(t, motorActual(pr, t)) && i === 0 ? 64 : pr.song[off.p(t, pr.song[F.model + t], i)]) : pr.song[off.mix(t, i - 8)]; }

export const D_ = D;
