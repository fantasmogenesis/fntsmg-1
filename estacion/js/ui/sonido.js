// Sonido: el motor de cada pista con sus 8 perillas (EDIT), los presets de fábrica, los dos LFO, el ARP (o NOTE REPEAT,
// según el motor) y el banco de sonidos del usuario (el mismo para todos los proyectos): renombrar, borrar, usar en la pista y guardar.
import { h, icono, iconoMotor, perilla, aviso, explicar, preguntar, pedirTexto, cabeza, selectorPistas } from './util.js';
import { botonHold } from './secuencia.js';
import { t } from '../i18n.js';
import { E, on, emit, perilla as mandar, algo, elegirPista, hayProyecto, conProtocolo, asegurarParado, OBJ } from '../estado.js';
import { F, off, motorDe, lugarDe } from '../proyecto.js';
import { meta, presets, objetivo, resolver, esSinte, esRel, tocaNotas, familiaDe, perillasMotor, E_SAMPLE, E_DUB, sampleEn, BANCOS, motoresEnOrden, motorActual, nombreMotor } from '../meta.js';
import { PAG } from '../proto.js';

let raiz, banco = null, bancoErr = null, presetsAp = {}, verMotores = false;

/* los presets en el orden de la perilla PRESET del aparato (EDITADO, INICIAL, fábrica, banco): los da META tipo 4, por lugar */
function listaPresets(tk, m, id) {
  if (!conProtocolo()) return presets(tk, id).map(p => p.nombre);
  const k = tk + ',' + m + ',' + id;
  if (!presetsAp[k]) { presetsAp[k] = []; E.cliente.meta(4, tk, m).then(l => { presetsAp[k] = l; if (!enMano()) dibujar(); }).catch(() => { delete presetsAp[k]; }); }
  return presetsAp[k];
}

export function montar(el) {
  raiz = el; el.classList.add('fw');
  const offs = [on('proyecto', dibujar), on('meta', dibujar), on('sel', dibujar), on('pista', dibujar), on('perilla', dibujar), on('hold', dibujar), on('banco', () => { banco = null; presetsAp = {}; leerBanco(); }), on('conexion', () => { banco = null; presetsAp = {}; dibujar(); })];
  dibujar(); leerBanco();
  return () => offs.forEach(f => f());
}
const enMano = () => raiz?.querySelector('.kn.mueve');

/* una página de perillas del aparato: su nombre (EDIT 1/3) y las cuatro cajas, numeradas como los encoders. rige: la
   caja que cambia lo que dicen (y hasta dónde llegan) las demás; al moverla se rehacen las otras, no ella, para no
   quitarle el foco ni el arrastre */
function pagina(tk, rotulo, lista, rige) {
  const caja = ([pg, sub, k], n) => {
    const g = resolver(objetivo(tk, pg, sub, k, E.ajustes), E.pr);
    if (!g || !g.nombre) return h('div.kn.barra.muerta', {}, h('span.cab', {}, h('span.nm', {}, h('i', {}, n + 1), '–'), h('span.vl', {}, '–')), h('span.pista'));
    return perilla({ num: n + 1, nombre: g.nombre, min: g.min, max: g.max, valor: Math.min(g.max, g.get(E.pr)), estado: 'valor', fmt: g.fmt, forma: pg === PAG.EDIT,
      alCambiar: v => {
        mandar(tk, pg, sub, k, v);
        if (n === rige) cajas.forEach((c, i) => { if (i !== n) c.replaceWith(cajas[i] = caja(lista[i], i)); });
      } }).el;
  };
  const cajas = lista.map(caja);
  return h('div.pg', {}, h('span.eyebrow', {}, rotulo), h('div.cuatro', {}, ...cajas));
}
const fila = (pg, sub, n = 4) => Array.from({ length: n }, (_, k) => [pg, sub, k]);

function dibujar() {
  if (!raiz || enMano()) return;
  raiz.replaceChildren();
  if (!hayProyecto()) return;
  const tk = E.sel, pr = E.pr, m = pr.song[F.model + tk], id = motorActual(pr, tk), ps = listaPresets(tk, m, id);
  const f0 = familiaDe(tk, id), suyo = f0 === Math.min(tk, 4);
  /* v12: con DUB, EDIT tiene una cuarta página, TOCAR (cómo suena el acorde) */
  const conToca = pr.ver >= 12 && id === E_DUB, deEdit = n => `EDIT ${n}/${conToca ? 4 : 3}`;
  const motor = h('section.panel', {},
    h('header', {}, h('div', {}, h('div.eyebrow', {}, t('son.motor') + (suyo ? '' : ' · ' + meta.familias[f0])), h('h2.con-im', {}, iconoMotor(id, 32), nombreMotor(id)),
        h('span.eyebrow', {}, t(tocaNotas(tk, id) ? 'son.papelNotas' : 'son.papelGolpe'))),
      h('button.btn.g', { 'aria-expanded': verMotores, 'aria-pressed': verMotores, onclick: () => { verMotores = !verMotores; dibujar(); } }, t('son.cambiar'))),
    ...(verMotores ? [elegirMotor(tk, id)] : []),
    pagina(tk, deEdit(1), fila(PAG.EDIT, 0)),
    pagina(tk, deEdit(2), fila(PAG.EDIT, 1)),
    id === E_SAMPLE ? elegirSample(tk, m)
      : ps.length ? h('div.pg', {}, h('span.eyebrow', {}, t('son.presets')),
        h('div.rej', {}, ...ps.map((nombre, i) => h('button.caja', { type: 'button', onclick: async () => { await mandar(tk, PAG.EDIT, 0, 5, i); dibujar(); } }, nombre))))
      : h('p.muted', {}, t('son.sinPresets')));
  /* 0.11: la envolvente de la pista encima de la del motor (EDIT pág. 3); en la percusión, ATAQUE y CAÍDA */
  const rel = esRel(tk, id);
  const env = pr.ver >= 11 ? h('section.panel', {}, h('header', {}, h('div', {}, h('h3', {}, t('son.env')), h('p.muted', {}, t(rel ? 'son.envAyuda' : 'son.envAyudaPerc')))),
    pagina(tk, deEdit(3), fila(PAG.EDIT, 2, rel ? 4 : 2))) : null;
  const toca = conToca ? h('section.panel.toca', {}, h('header', {}, h('div', {}, h('h3', {}, t('son.toca')), h('p.muted', {}, t('son.tocaAyuda')))),
    pagina(tk, deEdit(4) + ' · TOCAR', fila(PAG.EDIT, 3), 0)) : null;
  const lfo = h('section.panel', {}, h('header', {}, h('h3', {}, 'LFO')),
    pagina(tk, 'LFO 1/2', fila(PAG.LFO, 0)), pagina(tk, 'LFO 2/2', fila(PAG.LFO, 1)));
  /* el ARP es del motor: uno que toca notas arpegia; uno de golpe tiene NOTE REPEAT (las pistas 1–4, desde el formato 10) */
  const notas = tocaNotas(tk, id), arp = esSinte(tk) || pr.ver >= 10 ? h('section.panel', {},
    h('header', {}, h('h3', {}, t(notas ? 'son.arp' : 'son.repeat')), h('span.estado', {}, t(pr.song[F.arp_on] >> tk & 1 ? 'son.arpOn' : 'son.arpOff'))),
    pagina(tk, pr.ver >= 8 ? 'ARP 1/2' : 'ARP', fila(PAG.ARP, 0)),
    ...(pr.ver >= 8 ? [pagina(tk, 'ARP 2/2', fila(PAG.ARP, 1))] : []),
    h('p.muted', {}, t(!notas ? 'son.repeatAyuda' : pr.ver >= 8 ? 'son.arpAyuda8' : 'son.arpAyuda'))) : null;
  raiz.append(
    cabeza(t('nav.sonido'), meta.pistas[tk] + (pr.ver >= 8 ? ' · ' + t('son.dePatron', { n: (pr.song[F.cur] % 16) + 1 }) : ''), botonHold(tk)),
    selectorPistas(meta.pistas, tk, E.mute, E.solo, elegirPista, meta.pistas.map((_, i) => motorActual(pr, i))),
    motor, ...(env ? [env] : []), ...(toca ? [toca] : []), h('div.dos', {}, lfo, ...(arp ? [arp] : [])), panelBanco(tk, m));
}

/* ---- ALGO: los motores que se pueden elegir, en el orden del aparato y agrupados por familia (la de la pista primero).
   Con un firmware de antes del formato 10 solo salen los de la pista ---- */
function elegirMotor(tk, id) {
  const grupos = [];
  for (const [x, n] of motoresEnOrden(tk)) {
    const f = familiaDe(tk, x);
    if (grupos.at(-1)?.f !== f) grupos.push({ f, l: [] });
    grupos.at(-1).l.push(h('button.caja.motor', { type: 'button', 'aria-pressed': x === id, onclick: async () => { await algo(tk, x); dibujar(); } }, iconoMotor(x, 48), h('span', {}, n)));
  }
  return h('div.pg', { role: 'group', 'aria-label': t('son.motor'), style: { gap: '10px' } }, ...grupos.map(({ f, l }, i) =>
    h('div.pg', {}, h('span.eyebrow', {}, i ? meta.familias[f] : t('son.deLaPista')), h('div.rej.motores', {}, ...l))));
}

/* ---- SAMPLE: el sample se elige con la perilla SAMPLE (página 0, perilla 1), por su lugar fijo de META 5 ---- */
function elegirSample(tk, m) {
  const v = E.pr.song[off.p(tk, m, 1)], actual = sampleEn(v)?.lugar;
  const bancos = BANCOS.map((nb, b) => ({ nb, l: meta.samples[b] || [] }));
  return h('div.pg', { style: { gap: '10px' } },
    h('div.pg', {}, h('h3', {}, t('son.sample')), h('p.muted', {}, t('son.sampleAyuda'))),
    ...bancos.map(({ nb, l }, b) => h('div.pg', {}, h('span.eyebrow', {}, b === 3 ? t('smp.tuyos') : nb),
      l.length ? h('div.rej', {}, ...l.map(x => h('button.caja', { type: 'button', 'aria-pressed': x.lugar === actual, 'aria-label': x.nombre + ' · ' + t('son.lugar', { n: x.lugar }),
        onclick: async () => { await mandar(tk, PAG.EDIT, 0, 1, x.lugar); dibujar(); } }, x.nombre)))
        : h('span.muted.chico', {}, b === 3 ? t('son.tuyosVacio') : '–'))));
}

/* ---- banco del usuario ---- */
async function leerBanco() {
  if (!conProtocolo()) { banco = null; return; }
  try { const b = await E.cliente.leerObjeto(OBJ.BANCO, 0); banco = desempacar(b); bancoErr = null; }
  catch (err) { bancoErr = err; banco = null; }
  if (!enMano()) dibujar();
}
/* el banco v4 (0.10, formato 10) guarda el motor (su número en el catálogo); el v3, el lugar. Aquí cada sonido lleva
 * los dos: el lugar para la pantalla y ALGO, el motor para escribirlo igual. Se escribe en la versión que se leyó */
let bancoVer = 3;
/* (el lugar se busca al usarlo: el proyecto puede llegar después que el banco) */
const sonidoBanco = (pista, m, nombre, p) => ({ pista, m, nombre, p,
  get motor() { return bancoVer >= 4 ? this.m : E.pr ? motorDe(E.pr.song, this.pista, this.m) : 255; },
  get modelo() { return bancoVer < 4 ? this.m : E.pr ? lugarDe(E.pr.song, this.pista, this.m) : -1; } });
function desempacar(d) {
  const n = d[1] || 0, o = [];
  bancoVer = (d[0] & 0x80) ? d[0] & 0x7f : 1;
  for (let k = 0; k < n; k++) {
    const b = d.subarray(2 + k * 21, 23 + k * 21), z = b.indexOf(0, 2);
    o.push(sonidoBanco(b[0], b[1], new TextDecoder().decode(b.subarray(2, z < 0 || z > 12 ? 12 : z)), [...b.subarray(13, 21)]));
  }
  return o;
}
function empacar(l) {
  const v4 = bancoVer >= 4, o = [v4 ? 0x80 | Math.min(bancoVer, 5) : 0x83, l.length];   /* (la que se leyó: en la v5 TIPO de DUB ya trae 9 acordes) */
  for (const b of l) { const nm = new Uint8Array(11); nm.set(new TextEncoder().encode(b.nombre).slice(0, 10)); o.push(b.pista, v4 ? b.motor : b.modelo, ...nm, ...b.p); }
  return Uint8Array.from(o);
}
/* desde el formato 10 un sonido del banco v4 trae su motor, que va en cualquier pista; antes, solo en la suya (o entre sintes) */
const compatible = (b, tk) => meta.cualquiera && bancoVer >= 4 ? b.motor < 255 : esSinte(tk) ? esSinte(b.pista) : b.pista === tk;

function panelBanco(tk, m) {
  const p = h('section.panel', {});
  const cab = h('header', {}, h('div', {}, h('h3', {}, t('son.banco')), h('p.muted', {}, t('son.bancoAyuda'))),
    h('button.btn.g', { disabled: !banco || banco.length >= 96, onclick: () => guardarEnBanco(tk, m) }, icono('mas'), t('son.guardarEnBanco')));
  p.append(cab);
  if (!conProtocolo()) { p.append(h('div.vacio', {}, icono('usb'), t('son.bancoSinAparato'))); return p; }
  if (bancoErr) { p.append(h('div.banda.mal', {}, h('p', {}, explicar(bancoErr)), h('button.btn.g.mini', { onclick: leerBanco }, t('reintentar')))); return p; }
  if (!banco) { p.append(h('p.muted', {}, t('cargando'))); return p; }
  if (!banco.length) { p.append(h('div.vacio', {}, icono('sonido'), h('b', {}, t('son.bancoVacio')), h('span.chico', {}, t('son.bancoVacioAyuda')))); return p; }
  const l = h('div.lista');
  banco.forEach((b, i) => {
    const ok = compatible(b, tk) && (meta.cualquiera || b.modelo >= 0);
    const nombre = h('span.nom', {}, b.nombre);
    const de = `${meta.pistas[b.pista]} · ${b.motor < 255 ? nombreMotor(b.motor) : ''}` + (ok ? '' : ' · ' + t('son.noCompatible'));
    l.append(h('div', {},
      h('span.n', {}, String(i + 1).padStart(2, '0')), nombre, h('span.muted.chico.sobra', {}, de),
      h('button.btn.g.mini', { disabled: !ok, onclick: () => usar(b, tk) }, t('son.usar')),
      h('button.ico', { 'aria-label': t('renombrar'), onclick: () => renombrar(i, nombre) }, icono('lapiz')),
      h('button.ico', { 'aria-label': t('borrar'), onclick: () => borrar(i) }, icono('basura'))));
  });
  p.append(l, h('p.muted.chico', {}, t('son.bancoCuenta', { n: banco.length })));
  return p;
}
async function usar(b, tk) {
  try {
    if (!await algo(tk, b.motor)) return;
    /* el aparato pone los sonidos del banco al final de la lista de PRESET: cargarlo así trae también su NIVEL */
    const l = await E.cliente.meta(4, tk, E.pr.song[F.model + tk]).catch(() => []), i = l.lastIndexOf(b.nombre);
    if (i >= 0) await mandar(tk, PAG.EDIT, 0, 5, i);
    else for (let k = 0; k < 7; k++) await mandar(tk, PAG.EDIT, k >> 2, k & 3, b.p[k]);
    aviso(t('son.usado', { n: b.nombre, p: meta.pistas[tk] }));
    dibujar();
  } catch (err) { aviso(explicar(err), { mal: true }); }
}
function renombrar(i, el) {
  const inp = h('input', { type: 'text', value: banco[i].nombre, maxlength: 10, 'aria-label': t('renombrar'), style: { width: '12ch' } });
  const fin = async ok => {
    const v = inp.value.trim().toUpperCase().slice(0, 10);
    inp.replaceWith(el);
    if (!ok || !v || v === banco[i].nombre) return;
    try { await E.cliente.nombre(i, v); banco[i].nombre = v; el.textContent = v; }
    catch (err) { aviso(explicar(err), { mal: true }); }
  };
  inp.addEventListener('keydown', e => { if (e.key === 'Enter') fin(true); if (e.key === 'Escape') fin(false); });
  inp.addEventListener('blur', () => fin(true));
  el.replaceWith(inp); inp.focus(); inp.select();
}
async function borrar(i) {
  if (!await preguntar(t('son.borrarTitulo', { n: banco[i].nombre }), t('son.borrarTexto'), t('borrar'))) return;
  try { await asegurarParado(); await E.cliente.borrar(OBJ.BANCO, i); banco.splice(i, 1); presetsAp = {}; dibujar(); }
  catch (err) { aviso(explicar(err), { mal: true }); }
}
async function guardarEnBanco(tk, m) {
  const sug = (meta.nombres[motorDe(E.pr.song, tk, m)] || 'SONIDO').slice(0, 7) + ' ' + (banco.length + 1);
  const nombre = await pedirTexto(t('son.nombreNuevo'), sug);
  if (!nombre) return;
  const p = Array.from({ length: 8 }, (_, i) => E.pr.song[off.p(tk, m, i)]);
  try {
    await asegurarParado();
    const nuevo = [...banco, sonidoBanco(tk, bancoVer >= 4 ? motorDe(E.pr.song, tk, m) : m, nombre, p)];
    await E.cliente.escribirObjeto(OBJ.BANCO, 0, empacar(nuevo));
    banco = nuevo; presetsAp = {}; aviso(t('son.guardado', { n: nombre })); dibujar();
  } catch (err) { aviso(explicar(err), { mal: true }); }
}
export { emit, perillasMotor };
