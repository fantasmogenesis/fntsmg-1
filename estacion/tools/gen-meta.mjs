// La tabla local de nombres de la Estación, sacada de las tablas del firmware (motores/src). La app la usa sin aparato
// y mientras el META del aparato no llega; con el aparato, los nombres de META mandan. Cuando exista fg_meta, esto
// lo lee de ahí. Uso: node estacion/tools/gen-meta.mjs [carpeta del firmware]  ->  estacion/js/meta-datos.js
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const AQUI = join(dirname(fileURLToPath(import.meta.url)), '..');
const R = process.argv[2] || join(AQUI, '..');  // de dónde se leen las tablas; se escribe siempre en esta estacion/
const lee = f => readFileSync(join(R, 'motores/src', f), 'utf8');
const box = lee('fg_box.c'), pre = lee('fg_presets.h'), smp = lee('fg_samples.c'), cand = lee('fg_cand.c');

/* un inicializador de C ({…} con cadenas y números) a JSON */
function llaves(src, name) {
  const at = src.search(new RegExp(`\\b${name}\\b[^=;]*=\\s*\\{`));
  if (at < 0) throw new Error('no está ' + name);
  let i = src.indexOf('{', at), d = 0, j = i;
  for (; j < src.length; j++) { const c = src[j]; if (c === '"') { j = src.indexOf('"', j + 1); continue; } if (c === '{') d++; else if (c === '}' && --d === 0) break; }
  return src.slice(i, j + 1).replace(/\/\*[\s\S]*?\*\//g, '');
}
function init(src, name) {
  const body = llaves(src, name).replace(/\{/g, '[').replace(/\}/g, ']');
  /* los identificadores (máscaras de C) no hacen falta aquí: valen 0; de las cadenas solo se quita el \1 (no se traduce) */
  const json = body.split(/("(?:[^"\\]|\\.)*")/).map((s, k) => k % 2 ? s.replace(/\\1/g, '') : s.replace(/[A-Za-z_]\w*/g, '0').replace(/(\d+)u\b/g, '$1')).join('');
  return JSON.parse(json.replace(/,\s*\]/g, ']'));
}

/* los números con nombre de C: cada nombre vale lo que dice su enum (E_*, FBX_EK_*, FGY_*, FGC_*…) */
const enumDe = (src, primero) => src.match(new RegExp(`enum\\s*\\{([^}]*\\b${primero}\\b[^}]*)\\}`))[1].split(',').map(x => x.trim()).filter(Boolean);
const VAL = {};
function valores(src, primero) {
  let v = 0;
  for (const x of enumDe(src, primero)) { const [n, e] = x.split('=').map(s => s.trim()); v = e != null ? +e : v; VAL[n] = v++; }
}
valores(box, 'E_BARRIDO');
valores(lee('fg_box.h'), 'FBX_EK_KICK');
valores(lee('fg_synth.h'), 'FGY_SH');
valores(lee('fg_cand.h'), 'FGC_IMPACTO');
valores(lee('fg_cand.h'), 'FGC_R_BOMBO');
for (const [f, p] of [['fg_kick.h', 'FGK_BARRIDO'], ['fg_snare.h', 'FGS_CAJA'], ['fg_metal.h', 'FGM_GRANIZO'], ['fg_perc.h', 'FGP_GOTA']]) valores(lee(f), p);
/* los #define de fg_box.c que van dentro de las tablas (X11, DMY, SAMPLE_L): se pegan antes de leerlas */
const DEF = Object.fromEntries([...box.matchAll(/^#define\s+(\w+)\s+(.*)$/gm)].map(m => [m[1], m[2].replace(/\/\*.*$/, '').trim()]));
const expande = s => { for (let k = 0; k < 4; k++) s = s.replace(/\b[A-Z][A-Z0-9_]*\b/g, n => n in DEF && !/\(/.test(DEF[n]) ? DEF[n] : n); return s; };
function numeros(src, name) {
  const body = expande(llaves(src, name)).replace(/[A-Za-z_]\w*/g, n => { if (!(n in VAL)) throw new Error(name + ': no sé cuánto vale ' + n); return VAL[n]; });
  return JSON.parse(body.replace(/\{/g, '[').replace(/\}/g, ']').replace(/,\s*\]/g, ']'));
}
const textos = (src, name) => JSON.parse(expande(llaves(src, name)).replace(/\{/g, '[').replace(/\}/g, ']').replace(/,\s*\]/g, ']'));

/* el catálogo: ENG[] (fg_box.c), con su clase, su modelo dentro de ella, sus perillas y sus presets */
const E_N = VAL.E_N, NONE = VAL.E_NONE;
const DEFMAP = numeros(box, 'DEFMAP'), ORD_D = numeros(box, 'ORD_D'), NORD_D = numeros(box, 'NORD_D'), ORD_Y = numeros(box, 'ORD_Y');
const PD = textos(box, 'PLAB_D'), PY = textos(box, 'PLAB_Y'), LAB = init(cand, 'FGC_LAB'), SAMPLE_L = JSON.parse(DEF.SAMPLE_L.replace(/\{/g, '[').replace(/\}/g, ']'));
const FGC_DEF = init(cand, 'FGC_DEF'), FGC_ROLE = numeros(cand, 'FGC_ROLE');
/* los de fábrica de los motores de antes: la tabla DEF de cada clase (lo que tiene al iniciarse: def_init) */
const DEFS = ['fg_kick.c', 'fg_snare.c', 'fg_metal.c', 'fg_perc.c', 'fg_synth.c'].map(f => init(lee(f), 'DEF'));
const MUESTRA = [VAL.FGK_SAMPLE, VAL.FGS_SAMPLE, VAL.FGM_SAMPLE, VAL.FGP_SAMPLE, VAL.FGY_SAMPLE];
const presets = n => n === '0' ? [] : init(pre, n).map(([nombre, p]) => ({ nombre, p }));
/* el que reemplaza a uno que salió (gone_id) */
const SALE = {};
for (const m of box.match(/static unsigned gone_id\([^)]*\)\s*\{([^}]*)\}/)[1].matchAll(/((?:id == E_\w+\s*(?:\|\|\s*)?)+)\?\s*(E_\w+)/g))
  for (const [, n] of m[1].matchAll(/id == (E_\w+)/g)) SALE[VAL[n]] = VAL[m[2]];

const motores = [];
for (const m of llaves(box, 'ENG').matchAll(/\[(E_\w+)\]\s*=\s*(ED_|EC_|EY_)?\(?\{?\s*"\\1([^"]*)",\s*([^)}]*)[)}]/g)) {
  const id = VAL[m[1]], nombre = m[3], a = m[4].split(',').map(s => s.trim());
  let k, sub, perillas, pr;
  if (m[2] === 'ED_') { k = VAL[a[0]]; sub = VAL[a[1]]; const [, i, j] = a[2].match(/PLAB_D\[(\d+)\]\[(\d+)\]/); perillas = PD[i][j]; pr = a[3]; }
  else if (m[2] === 'EC_') { k = VAL.FBX_EK_CAND; sub = VAL[a[0]]; perillas = LAB[sub].slice(0, 7); pr = a[1]; }
  else if (m[2] === 'EY_') { k = VAL.FBX_EK_SYNTH; sub = VAL[a[0]]; perillas = PY[sub]; pr = a[1]; }
  else { k = NONE; perillas = SAMPLE_L; pr = '0'; }               /* SAMPLE: de la clase de la pista */
  const rel = k === VAL.FBX_EK_SYNTH || (k === VAL.FBX_EK_CAND && FGC_ROLE[sub] === VAL.FGC_R_SINTE);
  /* la familia: la primera pista de DEFMAP que lo tiene (home_of desde el bombo); SAMPLE es de la pista donde esté */
  const familia = k === NONE ? null : Math.min(4, DEFMAP.findIndex(l => l.includes(id)));
  const fabrica = k === NONE ? DEFS.map((d, c) => d[MUESTRA[c]]) : k === VAL.FBX_EK_CAND ? FGC_DEF[sub] : DEFS[k][sub];
  motores[id] = { nombre, familia, rel, perillas, fabrica, presets: presets(pr), ...(id in SALE ? { sale: SALE[id] } : {}) };
}
if (motores.length !== E_N || motores.some(x => !x)) throw new Error('ENG[] incompleto: ' + motores.length + ' de ' + E_N);
/* el orden de ALGO dentro de cada familia (ORD_D, ORD_Y por lugar de DEFMAP): de aquí sale la lista de cada pista */
const familias = [0, 1, 2, 3, 4].map(r => (r < 4 ? ORD_D[r].slice(0, NORD_D[r]) : ORD_Y).map(m => DEFMAP[r][m]).filter(id => id < E_N));

const samples = n => [...smp.match(new RegExp(`${n}\\[\\] = \\{(.*)\\};`))[1].matchAll(/"([^"]*)"\}/g)].map(m => m[1]).slice(0, +(smp.match(new RegExp(`${n}_N = (\\d+)`)) || [0, 999])[1]);   /* un banco vacío trae un relleno: cuenta _N */

const M = {
  pistas: init(box, 'TN'),
  motores, mapa: DEFMAP, familias, familiaNombres: init(box, 'FAMN'),
  mezcla: init(box, 'MIXL'),
  fx: init(box, 'FXL'),
  fxDef: init(box, 'FXDEF'),
  fxPagina: init(box, 'FXPAGE'),
  condiciones: init(box, 'CONDS'),
  formas: init(box, 'SHAPES'),
  escalas: init(box, 'SCALEN'),
  performance: init(box, 'PERF').map(x => x[0]),
  /* DUB: los acordes de TIPO y TOCAR (EDIT pág. 4) */
  dubAcordes: init(box, 'DUB_CH'),
  toca: { modos: init(box, 'TOCA_MO'), inversiones: init(box, 'TOCA_IN'), pulsos: init(box, 'TOCA_PU') },
  samples: [samples('FG_SMP_KICK'), samples('FG_SMP_SNR'), samples('FG_SMP_TEX')],
};
const out = `// Generado por estacion/tools/gen-meta.mjs desde motores/src (fg_box.c, fg_cand.c, fg_presets.h, fg_samples.c y las tablas DEF de cada clase): no editar a mano.
export default ${JSON.stringify(M)};
`;
writeFileSync(join(AQUI, 'js/meta-datos.js'), out);
console.log('meta-datos.js:', out.length, 'B,', motores.length, 'motores,', familias.map(f => f.length).join('+'), 'por familia');
