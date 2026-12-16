// Secuencia: la pantalla de pasos del FM-1, en grande. Dos vistas, las dos editables: UNA PISTA (los 16 pasos en 4×4,
// como las 16 teclas) y LAS 8 (todas juntas, cada paso en el mismo dibujo, más angosto). Tocar un paso pone o quita el
// golpe, como en el aparato (los locks se quedan); mantenerlo abre su cajón. Sin hover, sin doble clic y sin menú
// contextual: en tableta y celular todo se hace con el dedo.
import { h, icono, iconoMotor, perilla } from './util.js';
import { t } from '../i18n.js';
import { E, on, paso as mandarPaso, perilla as mandarPerilla, tocar, patron, elegirPista, hayProyecto, hold, sostenido, puedeSostener } from '../estado.js';
import { F, NS, NONE, pasoVacio, pasoTieneAlgo } from '../proyecto.js';
import { meta, perillasMotor, nombreLock, fmtLock, baseLock, objetivo, resolver, motorActual, nombreMotor } from '../meta.js';
import { PAG } from '../proto.js';
import { pref } from '../almacen.js';

const cel = matchMedia('(max-width:820px)'), medio = matchMedia('(max-width:1100px)');
const MANTENER = 450;
let raiz, cabeza, barra, zona, cajon, extra, pads = [], cajonClave = '', vivos = [], diferido = 0, ultimoPos = null;
let vista = pref('vista') === 'todas' ? 'todas' : 'una', pag = 0, verMas = pref('verMas') ?? false, auK = pref('auK') ?? 1;
let foco = null;                 /* lo que se edita en el cajón: 'c' 'p' 'r' 'u' o el número de un lock */
let pulso = null, puntero = 'mouse', borrando = false;

const pistas = () => E.pr.pats[E.patron];
const st = (tk, s) => pistas()[tk].st[s];
const dos = n => String(n).padStart(2, '0');
const sg = v => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(v);
/* en el dock, el cajón vive junto a los pasos; en las demás pantallas sube desde abajo */
const enDock = () => vista === 'una' && !cel.matches;
const editable = () => !(vista === 'todas' && cel.matches);
function columnas() {
  if (vista === 'una') return 16;
  if (cel.matches) return 8;
  if (medio.matches) return 16;
  return Math.max(...pistas().map(tr => tr.len)) > 16 ? 32 : 16;
}
const paginas = () => Math.max(1, Math.ceil((vista === 'una' ? pistas()[E.sel].len : Math.max(...pistas().map(tr => tr.len))) / columnas()));
const rango = () => { const n = columnas(); return [pag * n, Math.min(NS, pag * n + n)]; };
const callada = tk => E.solo ? !(E.solo >> tk & 1) : !!(E.mute >> tk & 1);
const clasePista = tk => (E.solo >> tk & 1 ? '.solo' : '') + (callada(tk) ? '.callada' : '');

export function montar(el) {
  raiz = el;
  raiz.classList.add('sq');
  cajonClave = ''; pag = 0; borrando = false;
  const off = [
    on('proyecto', dibujar), on('meta', dibujar), on('pista', dibujar), on('sel', dibujar),
    on('paso', (p, tk, s) => {
      if (p !== E.patron) return;
      pintarPad(tk, s); pintarBarra();
      if (tk === E.sel) pintarCarriles();
      if (E.paso && E.paso.t === tk && E.paso.s === s) pintarCajon();
    }),
    on('estado', c => { if (c) { pintarCabeza(); pintarBarra(); pintarMudas(); } }),
    on('bpm', pintarCabeza), on('hold', pintarCabeza), on('perilla', () => pintarCajon()),
  ];
  cel.addEventListener('change', dibujar); medio.addEventListener('change', dibujar);
  let raf = 0;
  const cabezal = () => { raf = requestAnimationFrame(cabezal); pintarCabezal(); };
  raf = requestAnimationFrame(cabezal);
  addEventListener('keydown', teclas);
  dibujar();
  return () => {
    off.forEach(f => f()); cancelAnimationFrame(raf); clearTimeout(diferido); soltarPulso();
    cel.removeEventListener('change', dibujar); medio.removeEventListener('change', dibujar); removeEventListener('keydown', teclas);
    raiz = zona = cajon = cabeza = barra = extra = null;
  };
}

function dibujar() {
  if (!raiz) return;
  /* no rehacer la pantalla con un deslizador en la mano: se pierde el arrastre */
  if (raiz.querySelector('.kn.mueve')) { clearTimeout(diferido); diferido = setTimeout(dibujar, 300); return; }
  const antes = document.activeElement?.closest?.('.sq-pad');
  soltarPulso();
  if (!hayProyecto()) { raiz.replaceChildren(); return; }
  if (E.paso && (vista === 'una' && E.paso.t !== E.sel)) E.paso = null;
  cabeza = h('header.sq-top'); barra = h('div.sq-barra'); zona = h('div.sq-zona'); extra = h('div.sq-extra');
  cajon = h('aside.sq-cajon', { 'aria-label': t('sec.inspector') });
  zona.addEventListener('pointerdown', abajo); zona.addEventListener('pointermove', mover);
  zona.addEventListener('pointerup', arriba); zona.addEventListener('pointercancel', soltarPulso);
  zona.addEventListener('click', e => { const b = e.target.closest('.sq-pad'); if (b && e.detail === 0 && !b.classList.contains('fuera')) tocarPad(+b.dataset.t, +b.dataset.s); });
  zona.addEventListener('contextmenu', e => {
    const b = e.target.closest('.sq-pad'); if (!b) return;
    e.preventDefault();   /* en el dedo, mantener ya abre el cajón; con ratón el clic derecho es un atajo */
    if (puntero === 'mouse' && !b.classList.contains('fuera')) mantener(+b.dataset.t, +b.dataset.s);
  });
  cajonClave = '';
  raiz.replaceChildren(cabeza, barra, h('div.sq-cuerpo' + (vista === 'una' ? '.una' : '.todas'), {}, zona, cajon), extra);
  pintarCabeza(); pintarBarra(); pintarZona(); pintarCajon(); pintarExtra();
  if (antes) pads[+antes.dataset.t]?.[+antes.dataset.s]?.focus({ preventScroll: true });
}

/* ---- encabezado: «PATRÓN 01 · PISTA 1» a la izquierda, el tempo y el transporte a la derecha, y una línea ---- */
function pintarCabeza() {
  if (!cabeza || !E.pr) return;
  const una = vista === 'una';
  cabeza.replaceChildren(
    h('h1', {}, t('patron') + ' ' + dos(E.patron + 1), una ? ' · ' + t('pista') + ' ' + (E.sel + 1) : '',
      h('small', {}, una ? meta.pistas[E.sel] + ' · ' + nombreMotor(motorActual(E.pr, E.sel)) : t('sec.pistas8'))),
    h('div.sq-mando', {},
      h('span.sq-bpm', {}, h('b', {}, E.pr.song[F.bpm]), ' BPM'),
      botonHold(),
      h('button.btn.sq-play', { 'aria-pressed': E.tocando, 'aria-label': t(E.tocando ? 'parar' : 'tocar'), onclick: () => tocar(!E.tocando) }, icono(E.tocando ? 'parar' : 'tocar'), h('span', {}, t(E.tocando ? 'parar' : 'tocar')))));
}
/* HOLD de la pista (solo con un motor que sostiene la nota, en la pista que esté): el SOSTENER del ARP */
export function botonHold(tk = E.sel) {
  if (!puedeSostener(tk)) return null;
  const si = sostenido(tk);
  return h('button.btn.g.hold', { 'aria-pressed': si, title: t('hold.ayuda'), onclick: () => hold(tk, !si) }, t('hold'), h('span.quien', {}, ' · ' + meta.pistas[tk]));
}

/* ---- la vista y los 16 patrones ---- */
function pintarBarra() {
  if (!barra || !E.pr) return;
  const usados = E.pr.pats.map(pt => pt.some(tr => tr.st.some(x => x.v)));
  const nueva = [
    h('div.sq-vistas', { role: 'group', 'aria-label': t('sec.vista') }, ...['una', 'todas'].map(v => h('button', { type: 'button', 'data-k': 'v' + v, 'aria-pressed': vista === v, onclick: () => cambiarVista(v) }, t('sec.' + v)))),
    h('div.sq-pats', { role: 'group', 'aria-label': t('patrones') }, ...Array.from({ length: 16 }, (_, i) => h('button' + (usados[i] ? '.usado' : '') + (i === E.cur && E.tocando ? '.suena' : '') + (i === E.cola ? '.cola' : ''),
      { type: 'button', 'data-k': 'p' + i, 'aria-pressed': i === E.patron, 'aria-label': t('patron') + ' ' + (i + 1), onclick: () => { patron(i); E.paso = null; pag = 0; dibujar(); } }, i + 1))),
  ];
  const k = barra.contains(document.activeElement) ? document.activeElement.dataset.k : null;
  const corrido = barra.querySelector('.sq-pats')?.scrollLeft ?? 0;
  barra.replaceChildren(...nueva);
  /* en el celular los 16 van en una tira: que el elegido quede a la vista */
  const tira = barra.querySelector('.sq-pats'), sel = tira.children[E.patron];
  tira.scrollLeft = corrido;
  if (sel.offsetLeft - tira.offsetLeft < tira.scrollLeft || sel.offsetLeft - tira.offsetLeft + sel.offsetWidth > tira.scrollLeft + tira.clientWidth) tira.scrollLeft = sel.offsetLeft - tira.offsetLeft - tira.clientWidth / 2;
  if (k) barra.querySelector(`[data-k="${k}"]`)?.focus({ preventScroll: true });
}
function cambiarVista(v) {
  if (v === vista) return;
  vista = v; pref('vista', v);
  pag = E.paso ? Math.floor(E.paso.s / columnas()) : 0;
  dibujar();
  barra.querySelector(`[data-k="v${v}"]`)?.focus({ preventScroll: true });
}

/* ---- los pasos ---- */
function pintarZona() {
  if (!zona) return;
  soltarPulso();
  pads = Array.from({ length: 8 }, () => []);
  pag = Math.min(pag, paginas() - 1);
  const [a, b] = rango(), n = columnas(), una = vista === 'una';
  const pags = paginas() > 1 ? h('div.sq-pags', { role: 'group', 'aria-label': t('sec.pasos') }, ...Array.from({ length: paginas() }, (_, i) =>
    h('button', { type: 'button', 'data-p': i, 'aria-pressed': i === pag, onclick: () => { pag = i; pintarZona(); pintarCarriles(); zona.querySelector(`.sq-pags [data-p="${i}"]`)?.focus({ preventScroll: true }); } },
      h('span', {}, `${i * n + 1}–${Math.min(NS, (i + 1) * n)}`), h('i')))) : null;
  if (una) {
    const sel = h('div.sq-pistas', { role: 'group', 'aria-label': t('pista') }, ...Array.from({ length: 8 }, (_, tk) =>
      h('button' + clasePista(tk), { type: 'button', 'data-t': tk, 'aria-pressed': tk === E.sel, 'aria-label': meta.pistas[tk], onclick: () => { if (tk !== E.sel) { E.paso = null; elegirPista(tk); zona.querySelector(`.sq-pistas [data-t="${tk}"]`)?.focus({ preventScroll: true }); } } },
        h('b', {}, tk + 1), h('span', {}, nombreMotor(motorActual(E.pr, tk))))));
    const rej = h('div.sq-pads', { role: 'group', 'aria-label': meta.pistas[E.sel] });
    for (let s = a; s < b; s++) rej.append(crearPad(E.sel, s));
    zona.replaceChildren(sel, ...(pags ? [pags] : []), rej, h('p.sq-nota', {}, t('sec.ayudaPads')));
  } else {
    const regla = h('div.sq-regla', { style: { '--n': n }, 'aria-hidden': 'true' }, h('span'), ...Array.from({ length: n }, (_, i) => h('span', {}, i % 4 === 0 ? a + i + 1 : '')));
    const filas = Array.from({ length: 8 }, (_, tk) => {
      const fila = h('div.sq-fila' + clasePista(tk) + (tk === E.sel ? '.sel' : ''), { style: { '--n': n }, role: 'group', 'aria-label': meta.pistas[tk] },
        h('button.sq-tn', { type: 'button', 'aria-pressed': tk === E.sel, onclick: () => { if (tk !== E.sel) elegirPista(tk); else cambiarVista('una'); } },
          h('b', {}, tk + 1), h('small', {}, iconoMotor(motorActual(E.pr, tk)), nombreMotor(motorActual(E.pr, tk)))));
      for (let s = a; s < b; s++) fila.append(crearPad(tk, s));
      return fila;
    });
    zona.replaceChildren(...(pags ? [pags] : []), regla, ...filas, h('p.sq-nota', {}, t(editable() ? 'sec.ayudaPads' : 'sec.ayudaTodasCel')));
  }
  for (const fila of pads) for (const k in fila) pintarPad(+fila[k].dataset.t, +k);
  darTab(E.paso ? E.paso.t : E.sel, E.paso ? E.paso.s : a);
  ultimoPos = null; pintarCabezal();
}
function crearPad(tk, s) {
  const b = h('button.sq-pad', { type: 'button', 'data-t': tk, 'data-s': s, tabindex: -1 },
    h('i.b'), h('i.lk'), h('i.ac'), h('span.tx', {}, h('b'), h('em'), h('span.lks')));
  pads[tk][s] = b;
  return b;
}
/* un solo paso entra con TAB; los demás se recorren con las flechas */
function darTab(tk, s) {
  zona?.querySelectorAll('.sq-pad[tabindex="0"]').forEach(x => x.tabIndex = -1);
  const b = pads[tk]?.[s] || zona?.querySelector('.sq-pad');
  if (b) b.tabIndex = 0;
}
function pintarPad(tk, s) {
  const b = pads[tk]?.[s]; if (!b) return;
  const tr = pistas()[tk], x = tr.st[s], fuera = s >= tr.len;
  const conLock = !fuera && (x.au.length > 0 || x.lk.some(v => v !== NONE));
  const elegido = !!E.paso && E.paso.t === tk && E.paso.s === s;
  b.className = 'sq-pad' + (s % 4 === 0 ? ' q' : '') + (fuera ? ' fuera' : '') + (!fuera && x.v ? ' on' : '') + (!fuera && x.v === 2 ? ' acc' : '')
    + (conLock ? ' con-lock' : '') + (elegido ? ' elegido' : '') + (b.classList.contains('aqui') ? ' aqui' : '');
  /* como el aparato: redoble, y la condición o el % de azar; el desfase solo si no hay otra cosa */
  const r = !fuera && x.r > 1 ? '×' + x.r : '';
  let e = fuera ? '' : x.c ? meta.condiciones[x.c] : x.p < 100 ? x.p + '%' : '';
  if (!fuera && x.u && !r && !e && !(vista === 'una' && conLock)) e = sg(x.u);
  const [br, em] = b.querySelector('.tx').children;
  br.textContent = r; em.textContent = e;
  pintarLocks(b, tk, x, conLock);
  b.setAttribute('aria-disabled', fuera);
  b.setAttribute('aria-pressed', !fuera && x.v > 0);
  const locks = x.lk.filter(v => v !== NONE).length + x.au.length;
  b.setAttribute('aria-label', [`${meta.pistas[tk]}, ${t('sec.paso', { n: s + 1 })}`, fuera ? t('sec.fuera') : x.v ? t(x.v === 2 ? 'acento' : 'golpe') : t('vacio'), r, e, locks && !fuera ? t('sec.nlocks', { n: locks }) : ''].filter(Boolean).join(', '));
}
/* en UNA PISTA el pad es grande y dice qué lock trae, «NOMBRE valor» como las fichas del aparato; donde no cabe queda el cuadrito */
function pintarLocks(b, tk, x, conLock) {
  const caja = b.querySelector('.lks');
  caja.textContent = '';
  const todos = vista === 'una' && conLock ? [...Array.from(x.lk, (v, i) => [i, v]).filter(y => y[1] !== NONE), ...x.au.filter(y => x.lk[y[0]] === NONE)] : [];
  b.classList.toggle('con-lineas', todos.length > 0);
  const cabe = medio.matches ? 2 : 3, ver = todos.length > cabe ? cabe - 1 : todos.length;
  for (const [i, v] of todos.slice(0, ver)) {
    const n = nombreLock(E.pr, tk, i, v);
    caja.append(h('span', {}, h('span.n', {}, h('span.l', {}, n), h('span.c', {}, n.length > 5 ? n.slice(0, 4) : n)), h('span.v', {}, fmtLock(E.pr, tk, i, v).replace(/ ST$/, ''))));
  }
  if (todos.length > ver) caja.append(h('span', {}, h('span.n', {}, '+' + (todos.length - ver) + ' LOCKS')));
}
function pintarMudas() {
  zona?.querySelectorAll('.sq-pistas button, .sq-fila').forEach((el, i) => { el.classList.toggle('callada', callada(i)); el.classList.toggle('solo', !!(E.solo >> i & 1)); });
}
function pintarCabezal() {
  if (!zona || !E.pr) return;
  const k = E.tocando && E.cur === E.patron ? Array.from(E.pos).join() : '';
  if (k === ultimoPos) return;
  ultimoPos = k;
  zona.querySelectorAll('.sq-pad.aqui').forEach(c => c.classList.remove('aqui'));
  if (k) for (let tk = 0; tk < 8; tk++) pads[tk]?.[E.pos[tk]]?.classList.add('aqui');
  const p = k ? Math.floor(E.pos[E.sel] / columnas()) : -1;
  zona.querySelectorAll('.sq-pags button').forEach((x, i) => x.classList.toggle('suena', i === p));
}

/* ---- tocar un paso: tap = golpe sí o no; arrastrar a los de al lado = pintar; mantener = su cajón ---- */
function soltarPulso() {
  if (!pulso) return;
  clearTimeout(pulso.reloj); pulso.b.classList.remove('apretado'); pulso = null;
}
/* al levantar el dedo después de mantener, el navegador manda un clic a lo que quedó debajo (el cajón recién abierto): se traga ese */
function tragarToque() {
  const no = e => { e.preventDefault(); e.stopPropagation(); };
  const fin = () => { removeEventListener('pointerup', fin, true); removeEventListener('pointercancel', fin, true); setTimeout(() => removeEventListener('click', no, true), 350); };
  addEventListener('click', no, true); addEventListener('pointerup', fin, true); addEventListener('pointercancel', fin, true);
}
function abajo(e) {
  puntero = e.pointerType;
  const b = e.target.closest('.sq-pad'); if (!b || e.button > 0 || b.classList.contains('fuera')) return;
  soltarPulso();
  const tk = +b.dataset.t, s = +b.dataset.s, p = pulso = { id: e.pointerId, tk, s, b, x: e.clientX, y: e.clientY, largo: false, pinta: null };
  b.classList.add('apretado');
  try { zona.setPointerCapture(e.pointerId); } catch (err) {}   /* (un puntero que ya se soltó no se puede capturar) */
  p.reloj = setTimeout(() => { p.largo = true; b.classList.remove('apretado'); navigator.vibrate?.(8); if (puntero !== 'mouse') tragarToque(); mantener(tk, s); }, MANTENER);
}
function mover(e) {
  const p = pulso; if (!p || e.pointerId !== p.id || p.largo) return;
  if (Math.hypot(e.clientX - p.x, e.clientY - p.y) > 10) clearTimeout(p.reloj);
  const o = document.elementFromPoint(e.clientX, e.clientY)?.closest?.('.sq-pad');
  if (!o || !editable() || (o === p.b && p.pinta === null) || +o.dataset.t !== p.tk || o.classList.contains('fuera')) return;
  if (p.pinta === null) { clearTimeout(p.reloj); p.b.classList.remove('apretado'); p.pinta = st(p.tk, p.s).v ? 0 : 1; fijar(p.tk, p.s, p.pinta); }
  fijar(p.tk, +o.dataset.s, p.pinta);
}
function arriba(e) {
  const p = pulso; if (!p || e.pointerId !== p.id) return;
  soltarPulso();
  if (p.largo || p.pinta !== null || Math.hypot(e.clientX - p.x, e.clientY - p.y) > 12) return;
  if (e.altKey && editable()) { const x = st(p.tk, p.s); x.v = x.v === 2 ? 1 : 2; mandarPaso(E.patron, p.tk, p.s); return; }
  tocarPad(p.tk, p.s);
}
function fijar(tk, s, v) {
  const x = st(tk, s); if (!!x.v === !!v) return;
  x.v = v; mandarPaso(E.patron, tk, s);
}
function tocarPad(tk, s) {
  if (!editable()) return abrirEnUna(tk, s, false);
  if (tk !== E.sel) elegirPista(tk);
  darTab(tk, s);
  fijar(tk, s, st(tk, s).v ? 0 : 1);
}
function mantener(tk, s) {
  if (!editable()) return abrirEnUna(tk, s, true);
  const antes = E.paso;
  E.paso = { t: tk, s };
  if (tk !== E.sel) elegirPista(tk);
  else { if (antes) pintarPad(antes.t, antes.s); pintarPad(tk, s); pintarCajon(); }
  darTab(tk, s);
  asomar();
}
/* en el celular, LAS 8 es para ver: un paso te lleva a su pista, donde se edita a gusto */
function abrirEnUna(tk, s, conCajon) {
  vista = 'una'; pref('vista', vista); pag = Math.floor(s / 16);
  E.paso = conCajon ? { t: tk, s } : null;
  if (tk !== E.sel) elegirPista(tk); else dibujar();
  darTab(tk, s); pads[tk]?.[s]?.focus({ preventScroll: true });
  if (conCajon) asomar(); else pads[tk]?.[s]?.scrollIntoView({ block: 'center' });
}
function cerrar() {
  const a = E.paso; if (!a) return;
  E.paso = null; pintarPad(a.t, a.s); pintarCajon();
  pads[a.t]?.[a.s]?.focus({ preventScroll: true });
}

function teclas(e) {
  if (!zona?.isConnected || /INPUT|SELECT|TEXTAREA/.test(document.activeElement?.tagName) || e.target.closest?.('dialog')) return;
  if (e.key === 'Escape' && E.paso) { e.preventDefault(); cerrar(); return; }
  if (e.key === ' ' && !e.target.closest?.('button, [role="slider"]')) { e.preventDefault(); tocar(!E.tocando); return; }
  const b = e.target.closest?.('.sq-pad'); if (!b) return;
  const tk = +b.dataset.t, s = +b.dataset.s, una = vista === 'una';
  const mv = { ArrowLeft: [0, -1], ArrowRight: [0, 1], ArrowUp: una ? [0, -4] : [-1, 0], ArrowDown: una ? [0, 4] : [1, 0] }[e.key];
  if (mv) {
    e.preventDefault();
    const nt = (tk + mv[0] + 8) % 8, L = pistas()[nt].len, ns = (s + mv[1] + L) % L;
    const p = Math.floor(ns / columnas());
    if (p !== pag) { pag = p; pintarZona(); pintarCarriles(); }
    if (E.paso) mantener(nt, ns); else if (nt !== E.sel) elegirPista(nt);
    darTab(nt, ns); pads[nt]?.[ns]?.focus();
  } else if (e.key === 'Enter') { e.preventDefault(); if (!b.classList.contains('fuera')) mantener(tk, s); }
  else if ((e.key === 'Delete' || e.key === 'Backspace') && editable()) { e.preventDefault(); borrarPaso(tk, s); }
}
function borrarPaso(tk, s) { if (!pasoTieneAlgo(st(tk, s))) return; pistas()[tk].st[s] = pasoVacio(); mandarPaso(E.patron, tk, s); }

/* ---- el cajón del paso ---- */
function pintarCajon() {
  if (!cajon) return;
  if (E.paso && E.paso.s >= pistas()[E.paso.t].len) { const a = E.paso; E.paso = null; pintarPad(a.t, a.s); }
  const dock = enDock();
  cajon.classList.toggle('hoja', !dock);
  cajon.hidden = !dock && !E.paso;
  const clave = E.paso ? `${E.patron}.${E.paso.t}.${E.paso.s}.${foco}` : dock ? `pista.${E.patron}.${E.sel}` : '';
  /* mismo paso y mismo control: se ponen los valores al día sin rehacer (el dedo sigue en el deslizador) */
  if (clave && cajon.firstChild && (clave === cajonClave || cajon.querySelector('.kn.mueve'))) { vivos.forEach(f => f()); return; }
  const k = cajon.contains(document.activeElement) ? document.activeElement.dataset.k : null;
  const scroll = cajon.scrollTop;
  cajonClave = clave; vivos = [];
  cajon.replaceChildren();
  if (E.paso) cajonPaso(); else if (dock) panelPista(cajon, true);
  vivos.forEach(f => f());
  cajon.scrollTop = scroll;
  if (k) cajon.querySelector(`[data-k="${k}"]`)?.focus({ preventScroll: true });
  medirHoja();
}
function medirHoja() {
  requestAnimationFrame(() => {
    if (!raiz || !cajon) return;
    raiz.style.paddingBottom = !cajon.hidden && cajon.classList.contains('hoja') ? cajon.offsetHeight + 'px' : '';
  });
}
/* la hoja no debe tapar el paso que se está editando */
function asomar() {
  medirHoja();
  requestAnimationFrame(() => requestAnimationFrame(() => {
    const p = E.paso && pads[E.paso.t]?.[E.paso.s];
    if (!p || !cajon || cajon.hidden || !cajon.classList.contains('hoja')) return;
    const sobra = p.getBoundingClientRect().bottom - cajon.getBoundingClientRect().top + 12;
    if (sobra > 0) scrollBy({ top: sobra });
  }));
}
function cajonPaso() {
  const { t: tk, s } = E.paso, x = () => st(tk, s), pr = () => E.pr;
  const mandar = () => mandarPaso(E.patron, tk, s);
  const estado = h('span.sq-est');
  vivos.push(() => { const v = x().v; estado.textContent = v === 2 ? t('acento') : v ? '' : t('sec.sinGolpe'); estado.classList.toggle('rojo', v === 2); });
  const boton = (sel, k, etiqueta, activo, alTocar) => {
    const b = h(sel, { type: 'button', 'data-k': k, onclick: alTocar }, etiqueta);
    vivos.push(() => b.setAttribute('aria-pressed', activo()));
    return b;
  };
  const golpe = h('div.sq-seg', { role: 'group' }, ...[[0, 'vacio'], [1, 'golpe'], [2, 'acento']].map(([v, k]) =>
    boton('button', 'g' + v, t(k), () => x().v === v, () => { if (x().v !== v) { x().v = v; mandar(); } })));

  const VALORES = [
    ['c', 'condicion', () => meta.condiciones[x().c], () => x().c !== 0],
    ['p', 'probabilidad', () => x().p + '%', () => x().p !== 100],
    ['r', 'ratchet', () => '×' + x().r, () => x().r !== 1],
    ['u', 'micro', () => sg(x().u) + '/16', () => x().u !== 0],
  ];
  const valores = h('div.sq-vals', {}, ...VALORES.map(([k, nombre, leer, cambiado]) => {
    const v = h('b');
    const b = h('button.sq-val', { type: 'button', 'data-k': k, 'aria-expanded': foco === k, onclick: () => { foco = foco === k ? null : k; pintarCajon(); } }, h('small', {}, t(nombre)), v);
    vivos.push(() => { v.textContent = leer(); b.classList.toggle('cambiado', cambiado()); });
    return b;
  }));
  let control = null;
  if (foco === 'c') control = h('div.sq-opc.seis', {}, ...meta.condiciones.map((c, i) => boton('button', 'c' + i, c, () => x().c === i, () => { x().c = i; mandar(); })));
  else if (foco === 'r') control = h('div.sq-opc', {}, ...[1, 2, 3, 4].map(r => boton('button', 'r' + r, '×' + r, () => x().r === r, () => { x().r = r; mandar(); })));
  else if (foco === 'p') control = deslizador({ nombre: t('probabilidad'), min: 1, max: 100, leer: () => x().p, fmt: v => v + '%', poner: v => { x().p = v; mandar(); } });
  else if (foco === 'u') control = deslizador({ nombre: t('micro'), min: -8, max: 7, leer: () => x().u, fmt: v => sg(v) + '/16', poner: v => { x().u = v; mandar(); } });

  /* los locks como fichas «NOMBRE valor», en las páginas del aparato: EDIT 1, EDIT 2 y la mezcla */
  const grupos = [['EDIT 1', 0], ['EDIT 2', 4], [t('sec.mezclaLocks'), 8]].map(([titulo, desde]) => {
    const fichas = Array.from({ length: 4 }, (_, j) => {
      const i = desde + j, nm = h('small'), v = h('b');
      const b = h('button.sq-ficha', { type: 'button', 'data-k': 'l' + i, 'aria-expanded': foco === i, onclick: () => { foco = foco === i ? null : i; pintarCajon(); } }, nm, v);
      vivos.push(() => {
        const lk = x().lk[i] !== NONE, au = x().au.some(y => y[0] === i);
        nm.textContent = nombreLock(pr(), tk, i, x().lk[i]) + (au ? ' · AUTO' : '');
        v.textContent = fmtLock(pr(), tk, i, lk ? x().lk[i] : baseLock(pr(), tk, i));
        b.classList.toggle('fijo', lk);
      });
      return b;
    });
    let abierto = null;
    if (typeof foco === 'number' && foco >= desde && foco < desde + 4) {
      const i = foco;
      const soltar = h('button.btn.g', { type: 'button', 'data-k': 'soltar', onclick: () => { x().lk[i] = NONE; mandar(); } }, t('sec.soltar'));
      vivos.push(() => { soltar.disabled = x().lk[i] === NONE; });
      const tocar = i === 7 && x().lk[i] >= 128 && x().lk[i] !== NONE;   /* (TOCAR del paso: se cambia en el aparato; aquí no se pisa con un NIVEL) */
      abierto = h('div.sq-lockctl', {}, tocar ? h('span', {}, 'TOCAR ' + fmtLock(pr(), tk, i, x().lk[i])) : deslizador({
        nombre: nombreLock(pr(), tk, i), min: 0, max: 127, color: 'var(--ink)', fmt: v => fmtLock(pr(), tk, i, v),
        leer: () => x().lk[i] !== NONE ? x().lk[i] : baseLock(pr(), tk, i), base: () => baseLock(pr(), tk, i), fijado: () => x().lk[i] !== NONE,
        poner: v => { x().lk[i] = v; if (!x().v) x().v = 1; mandar(); },
      }), soltar);
    }
    return h('div.sq-grupo', {}, h('span.sq-rot', {}, titulo), h('div.sq-fichas', {}, ...fichas), abierto);
  });

  const quitar = h('button.btn.g', { type: 'button', 'data-k': 'quitar', onclick: () => { x().lk.fill(NONE); x().au = []; mandar(); } }, t('sec.quitarLocks'));
  const borrar = h('button.btn.g', { type: 'button', 'data-k': 'borrar', onclick: () => borrarPaso(tk, s) }, icono('basura'), t('sec.borrarPaso'));
  vivos.push(() => { quitar.disabled = !x().au.length && x().lk.every(v => v === NONE); borrar.disabled = !pasoTieneAlgo(x()); });

  cajon.append(
    h('header.sq-ch', {}, h('h2', {}, `${t('sec.paso', { n: s + 1 })} · ${meta.pistas[tk]}`), estado,
      h('button.sq-x', { type: 'button', 'data-k': 'x', 'aria-label': t('cerrar'), onclick: cerrar }, icono('x'))),
    h('div.sq-col', {}, golpe, valores, control), h('div.sq-col', {}, ...grupos),
    h('div.sq-pie', {}, quitar, borrar));
}
/* un valor que se arrastra de lado, con − y + para afinar (lo mismo que girar la perilla un paso) */
function deslizador({ nombre, min, max, leer, poner, fmt, base = null, fijado = null }) {
  const k = perilla({ nombre, min, max, valor: leer(), fmt, estilo: 'barra', color: 'var(--ink)', estado: fijado ? (fijado() ? 'lock' : 'base') : 'valor', base: base ? base() : null,
    alCambiar: poner, alQuitar: fijado ? () => {} : null });
  const paso = d => { const v = Math.max(min, Math.min(max, leer() + d)); if (v !== leer() || (fijado && !fijado())) poner(v); };
  vivos.push(() => { if (!k.el.classList.contains('mueve')) k.poner(leer(), fijado ? (fijado() ? 'lock' : 'base') : 'valor', base ? base() : null); });
  return h('div.sq-desl', {},
    h('button', { type: 'button', 'aria-label': nombre + ' −1', onclick: () => paso(-1) }, '−'),
    k.el,
    h('button', { type: 'button', 'aria-label': nombre + ' +1', onclick: () => paso(1) }, '+'));
}

/* ---- la pista (SCL): largo, velocidad, euclídeo… En el dock vive en el cajón cuando no hay paso abierto ---- */
function panelPista(donde, dock) {
  const tk = E.sel;
  const perillas = [[PAG.SCL, 0, 0], [PAG.SCL, 0, 1], [PAG.SCL, 0, 2], [PAG.SCL, 0, 3], [PAG.SCL, 1, 1], [PAG.SCL, 1, 2], [PAG.SCL, 1, 3]].map(([pg, sub, i]) => {
    const g = () => resolver(objetivo(tk, pg, sub, i, E.ajustes), E.pr), a = g();
    const k = perilla({ nombre: a.nombre, min: a.min, max: a.max, valor: a.get(E.pr), estado: 'valor', color: 'var(--ink)', fmt: v => g().fmt(v), estilo: 'barra',
      alCambiar: v => { mandarPerilla(tk, pg, sub, i, v); if (!sub) { pintarZona(); pintarCarriles(); } } });
    k.el.dataset.k = 's' + sub + i;
    vivos.push(() => { if (!k.el.classList.contains('mueve')) k.poner(g().get(E.pr)); });
    return k.el;
  });
  donde.append(
    h('header.sq-ch', {}, h('h2', {}, `${meta.pistas[tk]} · SCL`), h('span.sq-est.con-im', {}, iconoMotor(motorActual(E.pr, tk)), nombreMotor(motorActual(E.pr, tk)))),
    ...(dock ? [h('p.sq-nota', {}, t('sec.mantenLocks'))] : []),
    h('div.sq-scl', {}, ...perillas));
}

/* ---- plegado: azar y automatización de la pista (y la pista, donde no cabe en el cajón) ---- */
function pintarExtra() {
  if (!extra) return;
  const abrir = h('button.btn.g', { type: 'button', 'aria-expanded': verMas, onclick: () => { verMas = !verMas; pref('verMas', verMas); pintarExtra(); extra.firstChild.focus({ preventScroll: true }); } },
    icono(verMas ? 'subir' : 'bajar'), t(verMas ? 'sec.menos' : enDock() ? 'sec.masDock' : 'sec.mas'));
  extra.replaceChildren(abrir);
  if (!verMas) return;
  extra.append(h('div.sq-carriles' + (vista === 'todas' ? '.alineado' : '')));
  if (!enDock()) { const p = h('section.sq-pista'); extra.append(p); const antes = vivos.length; panelPista(p, false); vivos.length = antes; }
  pintarCarriles();
}
function pintarCarriles() {
  const caja = extra?.querySelector('.sq-carriles'); if (!caja) return;
  if (caja.querySelector('.arrastra')) return;
  const [a, b] = rango(), n = columnas(), tk = E.sel, tr = pistas()[tk], nombres = perillasMotor(tk, motorActual(E.pr, tk));
  const carril = (titulo, valor, poner, quitar) => {
    const fila = h('div.sq-carril', { style: { '--n': n }, role: 'group', 'aria-label': titulo });
    for (let s = a; s < b; s++) {
      const bx = h('div.b', { 'data-s': s }, h('i'));
      fila.append(bx);
    }
    const pintar = () => fila.querySelectorAll('.b').forEach(bx => {
      const s = +bx.dataset.s, v = s < tr.len ? valor(s) : null;
      bx.className = 'b' + (s >= tr.len ? ' fuera' : v == null ? ' sin' : '') + (s % 4 === 0 ? ' q' : '');
      bx.firstChild.style.height = v == null ? '0' : Math.max(4, v * 100) + '%';
    });
    const en = e => {
      const bx = document.elementFromPoint(e.clientX, e.clientY)?.closest?.('.b'); if (!bx || bx.parentNode !== fila || bx.classList.contains('fuera')) return;
      const r = bx.getBoundingClientRect(), s = +bx.dataset.s;
      if (borrando) quitar(s); else poner(s, Math.max(0, Math.min(1, (r.bottom - e.clientY) / r.height)));
      pintar();
    };
    fila.addEventListener('pointerdown', e => { fila.classList.add('arrastra'); fila.setPointerCapture(e.pointerId); en(e); });
    fila.addEventListener('pointermove', e => { if (fila.classList.contains('arrastra')) en(e); });
    const fin = () => fila.classList.remove('arrastra');
    fila.addEventListener('pointerup', fin); fila.addEventListener('pointercancel', fin);
    pintar();
    return fila;
  };
  const azar = carril(t('probabilidad'),
    s => tr.st[s].v ? tr.st[s].p / 100 : null,
    (s, v) => { const x = tr.st[s]; if (!x.v) return; const p = Math.max(1, Math.round(v * 100)); if (p === x.p) return; x.p = p; mandarPaso(E.patron, tk, s); },
    s => { const x = tr.st[s]; if (x.v && x.p !== 100) { x.p = 100; mandarPaso(E.patron, tk, s); } });
  const elegir = h('select.sel', { 'aria-label': t('sec.perillaAuto'), onchange: e => { auK = +e.target.value; pref('auK', auK); pintarCarriles(); } },
    ...nombres.slice(0, 7).map((nm, i) => h('option', { value: i, selected: i === auK }, nm)));
  const auto = carril(t('automatizacion'),
    s => { const y = tr.st[s].au.find(z => z[0] === auK); return y ? y[1] / 127 : null; },
    (s, v) => {
      const x = tr.st[s], q = Math.round(v * 127), y = x.au.find(z => z[0] === auK);
      if (y) { if (y[1] === q) return; y[1] = q; }
      else if (x.au.length < 2) x.au.push([auK, q]); else x.au[1] = [auK, q];
      mandarPaso(E.patron, tk, s);
    },
    s => { const x = tr.st[s], i = x.au.findIndex(z => z[0] === auK); if (i >= 0) { x.au.splice(i, 1); mandarPaso(E.patron, tk, s); } });
  const goma = h('button.btn.g.sq-goma', { type: 'button', 'aria-pressed': borrando, onclick: () => { borrando = !borrando; pintarCarriles(); } }, icono('basura'), t('sec.borrarCarril'));
  caja.replaceChildren(
    h('div.sq-carril-cab', {}, h('b', {}, t('probabilidad') + ' · ' + meta.pistas[tk]), goma), azar,
    h('div.sq-carril-cab', {}, h('b', {}, t('automatizacion')), elegir), auto,
    h('p.sq-nota', {}, t('sec.ayudaCarriles')));
}
