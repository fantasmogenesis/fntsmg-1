// Piezas chicas de la interfaz: crear nodos, íconos SVG, la perilla, avisos y preguntas.
import { t } from '../i18n.js';
import ICONOS from '../iconos.js';
import { MOTORES } from '../meta.js';
import { tipoForma, curva, puntos } from '../formas.js';

export function h(tag, at = {}, ...hijos) {
  const [n, ...cls] = tag.split('.');
  const e = n === 'svg' || n === 'path' || n === 'circle' || n === 'line' || n === 'rect' || n === 'polyline' ? document.createElementNS('http://www.w3.org/2000/svg', n) : document.createElement(n || 'div');
  if (cls.length) e.setAttribute('class', cls.join(' '));
  for (const [k, v] of Object.entries(at || {})) {
    if (k.startsWith('aria-') && typeof v === 'boolean') { e.setAttribute(k, String(v)); continue; }
    if (v == null || v === false) continue;
    if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (k === 'style' && typeof v === 'object') for (const [a, b] of Object.entries(v)) a.startsWith('--') ? e.style.setProperty(a, b) : e.style[a] = b;
    else if (k === 'html') e.innerHTML = v;
    else e.setAttribute(k, v === true ? '' : v);
  }
  for (const c of hijos.flat(9)) if (c != null && c !== false) e.append(c.nodeType ? c : document.createTextNode(c));
  return e;
}
export const $ = (s, r = document) => r.querySelector(s);

/* el ícono de un motor: los mismos píxeles que en el aparato (motores/tools/iconos.txt). Siempre a 16, 32 o 48 px, para
   que cada píxel siga siendo un cuadro */
export function iconoMotor(id, px = 16) {
  const d = ICONOS[MOTORES[id]?.nombre];
  if (!d) return null;
  return h('svg.im', { viewBox: '0 0 16 16', width: px, height: px, 'shape-rendering': 'crispEdges', 'aria-hidden': 'true' }, h('path', { d }));
}

const P = {
  secuencia: 'M3 6h18M3 12h18M3 18h18M8 3v18M16 3v18', sonido: 'M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16zM12 12l4-4',
  mezcla: 'M6 3v18M12 3v18M18 3v18M4 15h4M10 8h4M16 12h4', samples: 'M2 12h3l2-6 3 12 3-9 2 5 2-2h5',
  proyectos: 'M4 4h16v16H4zM4 9h16M9 4v5', grabar: 'M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16zM12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6z',
  tocar: 'M7 4l13 8-13 8z', parar: 'M6 6h12v12H6z', usb: 'M9 7V3M15 7V3M7 7h10v5a5 5 0 0 1-10 0zM12 17v4',
  x: 'M6 6l12 12M18 6L6 18', mas: 'M12 5v14M5 12h14', subir: 'M12 19V5M6 11l6-6 6 6', bajar: 'M12 5v14M6 13l6 6 6-6',
  basura: 'M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13', lapiz: 'M4 20h4L19 9l-4-4L4 16zM14 6l4 4', ojo: 'M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12zM12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6z',
  lleno: 'M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5', luna: 'M20 14A8 8 0 1 1 10 4a6 6 0 0 0 10 10z', sol: 'M12 7a5 5 0 1 0 0 10 5 5 0 0 0 0-10zM12 1v2M12 21v2M4 4l1.5 1.5M18.5 18.5L20 20M1 12h2M21 12h2M4 20l1.5-1.5M18.5 5.5L20 4',
  globo: 'M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM3 12h18M12 3c3 3 3 15 0 18M12 3c-3 3-3 15 0 18', ayuda: 'M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM9.5 9a2.5 2.5 0 1 1 3.5 2.3c-.6.3-1 .9-1 1.7M12 17h.01',
  archivo: 'M6 3h8l4 4v14H6zM14 3v4h4', reloj: 'M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM12 7v5l3 2', aviso: 'M12 3l10 18H2zM12 10v5M12 18h.01',
  check: 'M5 12l5 5 9-10', onda: 'M2 12h2l2-5 3 10 3-14 3 16 3-9 2 2h2', copia: 'M8 8h12v12H8zM4 16V4h12', escena: 'M3 5h18v14H3zM8 21h8',
  glo: 'M12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6zM12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M5 19l2-2M17 7l2-2',
};
export function icono(n, cls = 'i') {
  const s = h('svg.' + cls, { viewBox: '0 0 24 24', 'aria-hidden': 'true' });
  s.append(h('path', { d: P[n] || P.x }));
  return s;
}

/* ---- la perilla: rótulo, valor y barra. Se desliza de lado (o rueda, o flechas); con el dedo, moverse hacia arriba o
   abajo hace scroll de la página y no toca el valor. «num» es el número de la perilla en el aparato (1–4). ---- */
export function perilla({ nombre = '', min = 0, max = 127, valor = 0, color = 'var(--ink)', fmt = String, estado = 'base', base = null, num = 0, alCambiar, alSoltar, alQuitar, desactivada = false, forma = false }) {
  const nm = h('span.nm'), tx = document.createTextNode(nombre), vl = h('span.vl');
  if (num) nm.append(h('i', {}, num));
  nm.append(tx);
  const k = { v: valor, min, max, fmt, estado, base };
  const frac = v => (v - k.min) / ((k.max - k.min) || 1);
  const lleno = h('i.lleno'), marca = h('i.marca'), pista = h('span.pista', {}, lleno, marca);
  /* forma: si la perilla tiene forma (CAÍDA, ONDA, FILTRO…), la barra se vuelve su curva, como en el aparato */
  const tipo = forma ? tipoForma(nombre) : null, linea = tipo ? h('polyline') : null;
  if (tipo) pista.append(h('svg.forma', { viewBox: '0 0 160 44', preserveAspectRatio: 'none', 'aria-hidden': 'true' }, h('line', { x1: 0, y1: 43.5, x2: 160, y2: 43.5 }), linea));
  const el = h('div.kn.barra', {}, h('span.cab', {}, nm, vl), pista);
  el.tabIndex = desactivada ? -1 : 0;
  el.setAttribute('role', 'slider'); el.setAttribute('aria-label', nombre); el.setAttribute('aria-valuemin', min); el.setAttribute('aria-valuemax', max);
  k.el = el;
  k.pintar = () => {
    lleno.style.background = k.estado === 'base' ? 'var(--ink-3)' : color;
    lleno.style.width = frac(k.v) * 100 + '%';
    if (k.base != null && k.estado === 'lock') { marca.style.display = ''; marca.style.left = frac(k.base) * 100 + '%'; } else marca.style.display = 'none';
    vl.textContent = k.fmt(k.v);
    if (tipo) { const f = curva(tipo, frac(k.v), vl.textContent); el.classList.toggle('forma', !!f); if (f) linea.setAttribute('points', puntos(f, 160, 44)); }
    el.classList.toggle('base', k.estado === 'base'); el.classList.toggle('lock', k.estado === 'lock'); el.classList.toggle('valor', k.estado === 'valor');
    el.classList.toggle('muerta', desactivada);
    el.setAttribute('aria-valuenow', k.v); el.setAttribute('aria-valuetext', vl.textContent);
  };
  k.poner = (v, estado = k.estado, base = k.base) => { k.v = v; k.estado = estado; k.base = base; k.pintar(); };
  k.nombre = s => { tx.textContent = s; el.setAttribute('aria-label', s); };
  k.pintar();
  if (desactivada) return k;
  const mover = v => { v = Math.max(k.min, Math.min(k.max, Math.round(v))); if (v === k.v && k.estado !== 'base') return; k.v = v; if (k.estado === 'base' && alQuitar) k.estado = 'lock'; k.pintar(); alCambiar?.(v); };
  const absoluto = e => { const r = pista.getBoundingClientRect(); return k.min + (k.max - k.min) * (e.clientX - r.left) / r.width; };
  deslizar(el, pista, { poner: e => mover(absoluto(e)), soltar: () => alSoltar?.(k.v) });
  let acc = 0;
  el.addEventListener('wheel', e => { e.preventDefault(); acc += e.deltaY - e.deltaX; const st = Math.trunc(acc / 24); if (st) { acc -= st * 24; mover(k.v - st); clearTimeout(k.wt); k.wt = setTimeout(() => alSoltar?.(k.v), 250); } }, { passive: false });
  el.addEventListener('keydown', e => {
    const d = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10 }[e.key];
    if (d) { e.preventDefault(); mover(k.v + d * (e.shiftKey ? 10 : 1)); alSoltar?.(k.v); }
    if ((e.key === 'Delete' || e.key === 'Backspace') && alQuitar) { e.preventDefault(); alQuitar(); }
  });
  return k;
}

/* arrastrar de lado sobre una caja: con ratón o lápiz responde al instante; con el dedo, hasta que el movimiento es de
   lado (si es hacia arriba o abajo, es scroll). Un toque corto sobre la barra pone el valor ahí. */
export function deslizar(el, pista, { poner, soltar }) {
  let id = null, x0 = 0, y0 = 0, va = false, enPista = false;
  const empieza = () => { va = true; el.classList.add('mueve'); };
  el.addEventListener('pointerdown', e => {
    if (e.button) return;
    id = e.pointerId; x0 = e.clientX; y0 = e.clientY; va = false;
    const r = pista.getBoundingClientRect(); enPista = e.clientY >= r.top - 12 && e.clientY <= r.bottom + 12;
    el.setPointerCapture(id); el.focus({ preventScroll: true });
    if (e.pointerType !== 'touch') { e.preventDefault(); empieza(); if (enPista) poner(e); }
  });
  el.addEventListener('pointermove', e => {
    if (e.pointerId !== id) return;
    if (!va) { const dx = Math.abs(e.clientX - x0); if (dx < 8 || dx <= Math.abs(e.clientY - y0)) return; empieza(); }
    poner(e);
  });
  const fin = e => {
    if (e.pointerId !== id) return;
    if (e.type === 'pointerup' && !va && enPista && Math.abs(e.clientX - x0) < 8 && Math.abs(e.clientY - y0) < 8) { va = true; poner(e); }
    id = null; el.classList.remove('mueve'); if (va) soltar?.();
  };
  el.addEventListener('pointerup', fin); el.addEventListener('pointercancel', fin);
}

/* la cabeza de una sección, como la de la Secuencia: qué es, en qué estás, y a la derecha sus mandos */
export function cabeza(titulo, sub, ...mandos) {
  const m = mandos.filter(Boolean);
  return h('div.sq-top', {}, h('h1', {}, titulo, sub ? h('small', {}, sub) : null), m.length ? h('div.sq-mando', {}, ...m) : null);
}
/* las 8 pistas como en la mezcla del aparato: número grande, nombre chico, la elegida invertida */
export function selectorPistas(nombres, sel, mute, solo, alElegir, motores = []) {
  return h('div.sq-pistas', { role: 'group' }, ...nombres.map((n, i) => h('button' + (solo >> i & 1 ? '.solo' : (mute >> i & 1) || solo ? '.callada' : ''),
    { type: 'button', 'data-t': i, 'aria-pressed': i === sel, 'aria-label': n, onclick: () => alElegir(i) }, h('b', {}, i + 1),
    h('span', {}, motores[i] != null ? iconoMotor(motores[i]) : null, n))));
}

/* ---- avisos que se van solos ---- */
export function aviso(texto, { mal = false, accion = null, ms = 4200 } = {}) {
  let c = $('.avisos'); if (!c) { c = h('div.avisos', { role: 'status', 'aria-live': 'polite' }); document.body.append(c); }
  const a = h('div.aviso' + (mal ? '.mal' : ''), {}, h('span', { style: { flex: 1 } }, texto));
  if (accion) a.append(h('button.btn.g.mini', { onclick: () => { accion.fn(); a.remove(); } }, accion.texto));
  c.append(a);
  setTimeout(() => a.remove(), accion ? ms * 2 : ms);
}
/* el texto en palabras de un error del aparato o del navegador */
export function explicar(err) {
  const c = err?.codigo || err?.message;
  const k = 'err.' + c;
  const s = t(k);
  return s === k ? t('err.otro', { c: c || '?' }) : s;
}

export function preguntar(titulo, texto, si = t('ok'), no = t('cancelar')) {
  return new Promise(ok => {
    const d = h('dialog', {}, h('form.cuerpo', { method: 'dialog' }, h('h2', {}, titulo), h('p.muted', {}, texto),
      h('div.fila', { style: { justifyContent: 'flex-end' } }, h('button.btn.g', { value: 'no' }, no), h('button.btn', { value: 'si' }, si))));
    document.body.append(d);
    d.addEventListener('close', () => { ok(d.returnValue === 'si'); d.remove(); });
    d.showModal();
  });
}
export function pedirTexto(titulo, valor = '', max = 10) {
  return new Promise(ok => {
    const inp = h('input', { type: 'text', value: valor, maxlength: max, required: true, style: { width: '100%', textTransform: 'uppercase' } });
    const d = h('dialog', {}, h('form.cuerpo', { method: 'dialog' }, h('h2', {}, titulo), inp,
      h('div.fila', { style: { justifyContent: 'flex-end' } }, h('button.btn.g', { value: 'no', formnovalidate: true }, t('cancelar')), h('button.btn', { value: 'si' }, t('ok')))));
    document.body.append(d);
    d.addEventListener('close', () => { ok(d.returnValue === 'si' ? inp.value.trim().toUpperCase().slice(0, max) : null); d.remove(); });
    d.showModal(); inp.select();
  });
}
export function bajarArchivo(nombre, datos, tipo = 'application/octet-stream') {
  const u = URL.createObjectURL(datos instanceof Blob ? datos : new Blob([datos], { type: tipo }));
  const a = h('a', { href: u, download: nombre }); document.body.append(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(u), 4000);
}
export const kb = n => n < 1024 ? n + ' B' : (n / 1024).toFixed(n < 10240 ? 1 : 0) + ' KB';
