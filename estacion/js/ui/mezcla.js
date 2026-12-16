// Mezcla y GLO: una tira por pista (ENV, las dos páginas, con mute, solo y nivel), los efectos globales (FX), los
// ajustes globales (GLO: tempo, swing, raíz, escala, mutes, RELOJ, IDIOMA del aparato, MIDI, la fuente del SIDECHAIN) y la CADENA.
import { h, perilla, deslizar, cabeza, iconoMotor } from './util.js';
import { t } from '../i18n.js';
import { E, on, perilla as mandar, mutes, idioma, hayProyecto, elegirPista } from '../estado.js';
import { pref } from '../almacen.js';
import { F } from '../proyecto.js';
import { meta, objetivo, resolver, motorActual } from '../meta.js';
import { PAG } from '../proto.js';

const cel = matchMedia('(max-width:820px)');
let raiz, medidores = [], raf = 0, verMas = pref('mezMas') ?? false;

/* un fader (vertical) o un deslizador de lado (el paneo, con el centro marcado): se arrastra, rueda o flechas. De lado,
   el dedo que va hacia arriba o abajo hace scroll; el paneo se queda en el centro si se suelta casi ahí */
function deslizador({ nombre, min, max, valor, fmt, alCambiar, vertical = false, centro = null }) {
  const lleno = h('i.lleno'), perno = h('i.perno'), vl = h('span.vl', {}, fmt(valor));
  const pista = h('div.pista', {}, ...(centro != null ? [h('i.centro')] : []), lleno, perno);
  const el = h('div.desl' + (vertical ? '.v' : '.h'), { role: 'slider', tabindex: 0, 'aria-label': nombre, 'aria-valuemin': min, 'aria-valuemax': max, 'aria-orientation': vertical ? 'vertical' : 'horizontal' },
    h('span.nm', {}, nombre), pista, vl);
  let v = valor;
  const pintar = () => {
    const f = (v - min) / (max - min), c = centro != null ? (centro - min) / (max - min) : 0;
    const a = Math.min(f, c) * 100, b = Math.abs(f - c) * 100;
    if (vertical) { lleno.style.bottom = a + '%'; lleno.style.height = b + '%'; perno.style.bottom = f * 100 + '%'; }
    else { lleno.style.left = a + '%'; lleno.style.width = b + '%'; perno.style.left = f * 100 + '%'; }
    vl.textContent = fmt(v); el.setAttribute('aria-valuenow', v); el.setAttribute('aria-valuetext', vl.textContent);
  };
  const poner = n => { n = Math.max(min, Math.min(max, Math.round(n))); if (n === v) return; v = n; pintar(); alCambiar(v); };
  const desde = e => { const r = pista.getBoundingClientRect(), n = min + (max - min) * (vertical ? (r.bottom - e.clientY) / r.height : (e.clientX - r.left) / r.width); return centro != null && Math.abs(n - centro) <= 3 ? centro : n; };
  if (vertical) {
    pista.addEventListener('pointerdown', e => { pista.setPointerCapture(e.pointerId); el.classList.add('mueve'); poner(desde(e)); e.preventDefault(); el.focus({ preventScroll: true }); });
    pista.addEventListener('pointermove', e => { if (pista.hasPointerCapture(e.pointerId)) poner(desde(e)); });
    const fin = () => el.classList.remove('mueve');
    pista.addEventListener('pointerup', fin); pista.addEventListener('pointercancel', fin);
  } else deslizar(el, pista, { poner: e => poner(desde(e)) });
  el.addEventListener('keydown', e => { const d = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[e.key]; if (d) { e.preventDefault(); poner(v + d * (e.shiftKey ? 8 : 1)); } });
  el.addEventListener('wheel', e => { e.preventDefault(); poner(v - Math.sign(e.deltaY)); }, { passive: false });
  pintar();
  return el;
}

export function montar(el) {
  raiz = el; el.classList.add('fw');
  const offs = [on('proyecto', dibujar), on('meta', dibujar), on('ajustes', dibujar), on('estado', c => c && pintarMutes()), on('bpm', dibujar), on('sel', dibujar)];
  cel.addEventListener('change', dibujar);
  dibujar();
  const medir = () => { raf = requestAnimationFrame(medir); medidores.forEach((m, tk) => { if (m) m.el.style[m.eje] = (E.niveles[tk] * 100 / 127) + '%'; }); };
  raf = requestAnimationFrame(medir);
  return () => { offs.forEach(f => f()); cel.removeEventListener('change', dibujar); cancelAnimationFrame(raf); };
}
const enMano = () => raiz?.querySelector('.kn.mueve, .desl.mueve');

/* «num» es la perilla del aparato (1–4) */
function kn(tk, pg, sub, k, num = k + 1) {
  const g = resolver(objetivo(tk, pg, sub, k, E.ajustes), E.pr);
  if (!g) return h('div.kn.barra.muerta', {}, h('span.cab', {}, h('span.nm', {}, h('i', {}, num), '–'), h('span.vl', {}, '–')), h('span.pista'));
  return perilla({ num, nombre: g.nombre, min: g.min, max: g.max, valor: g.get(E.pr), estado: 'valor', fmt: g.fmt, alCambiar: v => mandar(tk, pg, sub, k, v) }).el;
}
const pagina = (rotulo, pg, sub) => h('div.pg', {}, h('span.eyebrow', {}, rotulo), h('div.cuatro', {}, ...[0, 1, 2, 3].map(k => kn(0, pg, sub, k))));
function opciones(nombre, valores, actual, poner) {
  return h('div.pg', {}, h('span.eyebrow', {}, nombre),
    h('div.seg', { role: 'group', 'aria-label': nombre }, ...valores.map((v, i) => h('button', { type: 'button', 'aria-pressed': i === actual, onclick: () => poner(i) }, v))));
}

/* ---- una pista en la mezcla: nombre (la elige), volumen, paneo, envíos, mute y solo ---- */
const clasePista = tk => (tk === E.sel ? '.sel' : '') + (E.solo >> tk & 1 ? '.solo' : (E.mute >> tk & 1) || E.solo ? '.callada' : '');
const nombrePista = tk => h('button.tira-n', { type: 'button', 'aria-pressed': tk === E.sel, 'aria-label': meta.pistas[tk], onclick: () => elegirPista(tk) }, h('b', {}, tk + 1), iconoMotor(motorActual(E.pr, tk)), h('span', {}, meta.pistas[tk]));
const botonMute = tk => h('button.btn.g.mini.mute', { type: 'button', 'data-t': tk, 'aria-pressed': !!(E.mute >> tk & 1), 'aria-label': t('mute') + ' ' + meta.pistas[tk], onclick: () => mutes(E.mute ^ 1 << tk, E.solo) }, 'M');
const botonSolo = tk => h('button.btn.g.mini.solo', { type: 'button', 'data-t': tk, 'aria-pressed': !!(E.solo >> tk & 1), 'aria-label': t('solo') + ' ' + meta.pistas[tk], onclick: () => mutes(E.mute, E.solo ^ 1 << tk) }, 'S');
function volumen(tk, vertical) {
  const vol = resolver(objetivo(tk, PAG.ENV, 0, 0), E.pr);
  return deslizador({ nombre: 'VOLUMEN', vertical, min: 0, max: 127, valor: vol.get(E.pr), fmt: vol.fmt, alCambiar: v => mandar(tk, PAG.ENV, 0, 0, v) });
}
function tira(tk) {
  const med = h('i'); medidores[tk] = { el: med, eje: 'height' };
  const pan = resolver(objetivo(tk, PAG.ENV, 0, 1), E.pr);
  return h('div.tira' + clasePista(tk), { 'data-t': tk },
    nombrePista(tk),
    h('div.canal', {}, h('div.medidor-v', { 'aria-hidden': 'true' }, med), volumen(tk, true)),
    deslizador({ nombre: 'PANEO', min: 0, max: 127, centro: 64, valor: pan.get(E.pr), fmt: pan.fmt, alCambiar: v => mandar(tk, PAG.ENV, 0, 1, v) }),
    kn(tk, PAG.ENV, 0, 2), kn(tk, PAG.ENV, 0, 3),
    ...(verMas ? [0, 1, 2, 3].map(k => kn(tk, PAG.ENV, 1, k)) : []),
    h('div.ms', {}, botonMute(tk), botonSolo(tk)));
}
/* celular: una fila por pista y, bajo la elegida, sus demás perillas */
function renglon(tk) {
  const med = h('i'); medidores[tk] = { el: med, eje: 'width' };
  const f = h('div.fila-mez' + clasePista(tk), { 'data-t': tk }, nombrePista(tk),
    h('div.pg', { style: { gap: '2px' } }, volumen(tk, false), h('div.prog', { 'aria-hidden': 'true', style: { height: '3px', marginRight: '36px' } }, med)),
    botonMute(tk), botonSolo(tk));
  if (tk !== E.sel) return [f];
  return [f, h('div.envios', {}, ...[1, 2, 3].map(k => kn(tk, PAG.ENV, 0, k))),
    ...(verMas ? [h('div.envios.cuatro-env', {}, ...[0, 1, 2, 3].map(k => kn(tk, PAG.ENV, 1, k)))] : [])];
}

/* la cadena muestra hasta la última fila usada y una libre (nunca menos de cuatro) */
const filasCadena = s => Math.min(16, Math.max(4, [...Array(16).keys()].reverse().find(r => s[F.crow + r] !== 255) + 2 || 4));
function filaCadena(s, r) {
  const p = s[F.crow + r], rep = s[F.crep + r];
  return h('div' + (p === 255 ? '.vacia' : ''), {}, h('span.n', {}, String(r + 1).padStart(2, '0')),
    h('select.sel', { 'aria-label': t('patron'), onchange: e => { mandar(r, PAG.CADENA, 0, 0, +e.target.value); dibujar(); } },
      h('option', { value: 0, selected: p === 255 }, '–'), ...Array.from({ length: 16 }, (_, i) => h('option', { value: i + 1, selected: p === i }, t('patron') + ' ' + (i + 1)))),
    h('select.sel', { 'aria-label': t('mez.veces'), disabled: p === 255, onchange: e => mandar(r, PAG.CADENA, 0, 1, +e.target.value) },
      ...Array.from({ length: 16 }, (_, i) => h('option', { value: i + 1, selected: rep === i + 1 }, '×' + (i + 1)))));
}

function dibujar() {
  if (!raiz || enMano()) return;
  raiz.replaceChildren(); medidores = [];
  if (!hayProyecto()) return;
  const s = E.pr.song;
  const pistas = Array.from({ length: 8 }, (_, tk) => tk);
  const tiras = cel.matches ? h('div.filas-mez', {}, ...pistas.flatMap(renglon)) : h('div.tiras', {}, ...pistas.map(tira));
  const fx = h('section.panel', {}, h('header', {}, h('div', {}, h('h3', {}, t('mez.fx')), h('p.muted', {}, t('mez.fxAyuda')))),
    pagina('FX 1/3', PAG.FX, 0), pagina('FX 2/3', PAG.FX, 1),
    ...(E.pr.ver >= 11 ? [pagina('FX 3/3 · GATE', PAG.FX, 2), h('p.muted', {}, t('mez.gateAyuda'))] : []));
  const glo = h('section.panel', {}, h('header', {}, h('div', {}, h('h3', {}, t('mez.glo')), h('p.muted', {}, t('mez.gloAyuda')))),
    pagina('GLO 1/4', PAG.GLO, 0),
    opciones(t('mez.mutes'), [t('mez.alInstante'), t('mez.alCompas')], s[F.muteq], v => { mandar(0, PAG.GLO, 1, 0, v); dibujar(); }),
    opciones(t('mez.reloj'), [t('mez.relojNo'), t('mez.relojEntra'), t('mez.relojSale'), t('mez.relojAmbos')], s[F.reloj], v => { mandar(0, PAG.GLO, 1, 1, v); dibujar(); }),
    h('p.muted', {}, t('mez.relojAyuda')),
    opciones(t('mez.notas'), [t('mez.relojNo'), t('mez.entran'), t('mez.salen'), t('mez.lasDos')], s[F.mnotes], v => { mandar(0, PAG.GLO, 1, 3, v); dibujar(); }),
    /* GLO pág. 4 (formato 10): la pista que agacha a las demás con su SIDECHAIN (ENV pág. 2); NINGUNA = 8 */
    ...(E.pr.ver >= 10 ? [opciones(t('mez.sidechain'), [...meta.pistas, t('mez.ninguna')], Math.min(s[F.duck_src], 8), v => { mandar(0, PAG.GLO, 3, 0, v); dibujar(); }),
      h('p.muted', {}, t('mez.sidechainAyuda'))] : []),
    opciones(t('mez.idioma'), ['Español', 'English', 'Português'], E.ajustes.idioma, v => idioma(v)),
    h('p.muted', {}, t('mez.idiomaAyuda')));
  const cad = h('section.panel', {}, h('header', {}, h('div', {}, h('h3', {}, t('mez.cadena')), h('p.muted', {}, t('mez.cadenaAyuda'))),
    h('div.seg', {}, ...[0, 1].map(v => h('button', { type: 'button', 'aria-pressed': s[F.chain_on] === v, onclick: () => { mandar(0, PAG.CADENA, 0, 3, v); dibujar(); } }, t(v ? 'si' : 'no'))))),
    h('div.cadena', {}, ...Array.from({ length: filasCadena(s) }, (_, r) => filaCadena(s, r))));
  raiz.append(cabeza(t('mez.titulo'), E.pr.ver >= 8 ? t('mez.dePatron', { n: (E.pr.song[F.cur] % 16) + 1 }) : 'ENV · FX · GLO'),
    h('section.panel', {}, h('header', {}, h('div', {}, h('h3', {}, t('mez.mezcla')), h('p.muted', {}, t('mez.mezclaAyuda'))),
      h('button.btn.g.mini', { type: 'button', 'aria-expanded': verMas, onclick: () => { verMas = !verMas; pref('mezMas', verMas); dibujar(); } }, t(verMas ? 'mez.menos' : 'mez.mas'))), tiras),
    h('div.dos', {}, fx, glo), cad);
}
function pintarMutes() {
  raiz?.querySelectorAll('.btn.mute').forEach(b => b.setAttribute('aria-pressed', !!(E.mute >> b.dataset.t & 1)));
  raiz?.querySelectorAll('.btn.solo').forEach(b => b.setAttribute('aria-pressed', !!(E.solo >> b.dataset.t & 1)));
  raiz?.querySelectorAll('.tira, .fila-mez').forEach(f => {
    const tk = +f.dataset.t, solo = !!(E.solo >> tk & 1);
    f.classList.toggle('solo', solo); f.classList.toggle('callada', !solo && !!((E.mute >> tk & 1) || E.solo));
  });
}
