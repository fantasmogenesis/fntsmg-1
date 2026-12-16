// Grabar: el visual a 1080×1080 con el audio USB del FM-1 («FNTSMG-1», antes «Felucca») en un solo video, o las 8 pistas en 8 WAV.
// El audio se pide sin cancelación de eco, sin supresión de ruido y sin control de ganancia: así llega igual que sale del aparato.
// Con el video, mientras estás en Grabar el FM-1 manda la mezcla (AUDIO USB = MEZCLA, con los efectos) en los canales 1-2; con las
// pistas, cada una en su canal. Al salir regresa como estaba. MP4 si el navegador lo graba, si no WebM. Las pistas se escriben al
// disco mientras suenan (una toma larga no llena la memoria). El modo escenario es el visual a pantalla completa con el botón de grabar.
import { h, icono, aviso, bajarArchivo, preguntar, cabeza } from './util.js';
import { t } from '../i18n.js';
import { E, on, emit, conProtocolo } from '../estado.js';
import { nombreMotor, motorActual } from '../meta.js';
import { mostrarEn, paleta, PALETAS, forzarCuadro } from './espejo.js';
import { pref } from '../almacen.js';

const FORMATOS = ['video/mp4;codecs=avc1.42E01E,mp4a.40.2', 'video/mp4;codecs=avc1,mp4a', 'video/mp4', 'video/webm;codecs=vp9,opus', 'video/webm;codecs=vp8,opus', 'video/webm'];
const PISTA = /felucca|fntsmg|fm-?1|m-?vave/i;
let raiz, entradas = [], elegida = pref('audioId') ?? '', stream = null, ctx = null, fuenteNodo = null, analizador = null, medT = 0, audioMal = null, buscando = false;
/* las 8 pistas en WAV esperan: Chrome en la Mac solo da 2 canales de una entrada USB. Mientras, solo video con la mezcla */
const CON_PISTAS = false;
let modo = CON_PISTAS && pref('recModo') === 'pistas' ? 'pistas' : 'video', canales = 0, picos = null, medidores = null, montado = false;
const G = { rec: null, partes: [], t0: 0, lienzo: null, quitar: null, tomas: [], fondo: 0, pistas: null };
export const grabando = () => !!G.rec || !!G.pistas;

/* AUDIO USB (AJUSTE 1): 1 la mezcla en 1-2, 0 las 8 pistas. Se pide prestado mientras estás en Grabar y se devuelve al salir;
 * usb: lo que el aparato tenía (null: no se ha pedido o su firmware no lo tiene) */
let usbAntes = null, usbHay = null;
const usbQuiero = () => modo === 'video' ? 1 : 0;
async function prestarUsb() {
  if (!E.cliente || !conProtocolo() || E.conexion === 'demo') { usbHay = null; return; }
  try { const v = await E.cliente.ajuste(1); if (!montado) return; if (usbAntes == null) usbAntes = v; usbHay = true; if (v !== usbQuiero()) await E.cliente.ajuste(1, usbQuiero()); }
  catch (e) { usbHay = false; }
}
function devolverUsb() {
  if (usbAntes != null && E.cliente && conProtocolo()) E.cliente.ajuste(1, usbAntes).catch(() => {});
  usbAntes = null;
}
addEventListener('pagehide', devolverUsb);   /* (cerrar la pestaña en Grabar: el aparato no se queda con la mezcla guardada) */

export function formato() { if (!globalThis.MediaRecorder) return null; return FORMATOS.find(f => MediaRecorder.isTypeSupported(f)) || null; }

export function montar(el) {
  raiz = el; montado = true; el.classList.add('fw');
  const offs = [on('grabando', dibujar), on('conexion', () => prestarUsb().then(dibujar))];
  dibujar();
  prestarUsb().then(dibujar);
  arrancarAudio();
  return () => { offs.forEach(f => f()); cancelAnimationFrame(medT); montado = false; raiz = null; if (!grabando()) { devolverUsb(); soltarAudio(); } };
}

/* Chrome solo da los nombres de las entradas cuando ya hay permiso de micrófono: si ya lo hay, se busca sola (FNTSMG-1 o Felucca) */
async function arrancarAudio() {
  if (stream || elegida === 'nada' || !navigator.mediaDevices?.enumerateDevices) return;
  let ok = false;
  try { ok = (await navigator.permissions.query({ name: 'microphone' })).state === 'granted'; } catch (e) {}
  if (ok) buscarFm(false);
}
const RAZON = { NotAllowedError: 'rec.sinPermiso', SecurityError: 'rec.sinPermiso', NotReadableError: 'rec.ocupada', AbortError: 'rec.ocupada', NotFoundError: 'rec.noFm', OverconstrainedError: 'rec.noFm' };
/* pide permiso (con cualquier entrada), lista las entradas y abre la del FM-1 */
async function buscarFm(pedir = true) {
  if (!navigator.mediaDevices?.getUserMedia) { audioMal = 'rec.sinMedios'; dibujar(); return; }
  buscando = true; audioMal = null; dibujar();
  try {
    if (pedir && !entradas.some(d => d.label)) { const s0 = await navigator.mediaDevices.getUserMedia({ audio: true }); s0.getTracks().forEach(x => x.stop()); }
    entradas = (await navigator.mediaDevices.enumerateDevices()).filter(d => d.kind === 'audioinput');
    const fm = entradas.find(d => PISTA.test(d.label));
    const guardada = entradas.find(d => d.deviceId === elegida && elegida);
    if (fm && (!guardada || !PISTA.test(guardada.label))) elegida = fm.deviceId;
    if (!fm && !guardada) { audioMal = entradas.some(d => d.label) ? 'rec.noFm' : 'rec.sinPermiso'; elegida = ''; }
    else await abrirAudio();
  } catch (e) { audioMal = RAZON[e.name] || 'rec.noAudio'; }
  buscando = false; dibujar();
}
async function abrirAudio() {
  soltarAudio();
  if (!elegida || elegida === 'nada') { pref('audioId', elegida); dibujar(); return; }
  try {
    const n = modo === 'pistas' ? 8 : 2;
    stream = await navigator.mediaDevices.getUserMedia({ audio: { deviceId: { exact: elegida }, echoCancellation: false, noiseSuppression: false, autoGainControl: false, channelCount: n, sampleRate: 44100 } });
    pref('audioId', elegida); audioMal = null;
    const st = stream.getAudioTracks()[0].getSettings();
    canales = st.channelCount || n;
    ctx = new AudioContext(st.sampleRate ? { sampleRate: st.sampleRate } : {}); fuenteNodo = ctx.createMediaStreamSource(stream);
    if (modo === 'pistas') {                             /* un medidor por canal */
      const sp = ctx.createChannelSplitter(8); fuenteNodo.channelCountMode = 'explicit'; fuenteNodo.channelInterpretation = 'discrete'; fuenteNodo.connect(sp);
      medidores = Array.from({ length: 8 }, (_, i) => { const a = ctx.createAnalyser(); a.fftSize = 512; sp.connect(a, i); return a; });
      if (canales < 8) audioMal = 'rec.pocosCanales';
    } else { analizador = ctx.createAnalyser(); analizador.fftSize = 1024; fuenteNodo.connect(analizador); }
    stream.getAudioTracks()[0].onended = () => { soltarAudio(); audioMal = 'rec.noFm'; dibujar(); };
  } catch (e) { audioMal = RAZON[e.name] || 'rec.noAudio'; }
  dibujar();
}
function soltarAudio() { stream?.getTracks().forEach(x => x.stop()); stream = null; analizador = null; medidores = null; fuenteNodo = null; ctx?.close().catch(() => {}); ctx = null; canales = 0; }
async function cambiarModo(m) {
  if (m === modo || grabando()) return;
  modo = m; pref('recModo', m); audioMal = null;
  await prestarUsb();
  if (stream) await abrirAudio(); else dibujar();
}

export async function grabarONo() {
  if (modo === 'pistas') {
    if (!stream || canales < 8) { aviso(t(stream ? 'rec.pocosCanales' : (audioMal || 'rec.audioAyuda'), { n: canales }), { mal: true }); return; }
    return empezarPistas();
  }
  if (!stream && elegida !== 'nada' && !await preguntar(t('rec.sinAudioTitulo'), t(audioMal || 'rec.audioAyuda'), t('rec.grabarMudo'))) return;
  empezar();
}
export function empezar() {
  const f = formato();
  if (!f) { aviso(t('rec.sinGrabador'), { mal: true }); return; }
  const c = document.createElement('canvas'); c.width = c.height = 1080; c.dataset.fuera = '1';
  G.lienzo = c; G.quitar = mostrarEn(c);
  const s = c.captureStream(30);
  if (stream) stream.getAudioTracks().forEach(x => s.addTrack(x));
  G.partes = [];
  G.rec = new MediaRecorder(s, { mimeType: f, videoBitsPerSecond: 8_000_000, audioBitsPerSecond: 192_000 });
  G.rec.ondataavailable = e => e.data.size && G.partes.push(e.data);
  G.rec.onstop = () => {
    const tipo = f.split(';')[0], blob = new Blob(G.partes, { type: tipo }), ext = tipo === 'video/mp4' ? 'mp4' : 'webm';
    const d = new Date(), z = n => String(n).padStart(2, '0');
    G.tomas.unshift({ blob, url: URL.createObjectURL(blob), nombre: `fntsmg-${d.getFullYear()}-${z(d.getMonth() + 1)}-${z(d.getDate())}-${z(d.getHours())}${z(d.getMinutes())}${z(d.getSeconds())}.${ext}`, dur: (performance.now() - G.t0) / 1000, audio: !!stream });
    clearInterval(G.fondo); G.quitar?.(); G.lienzo = null; G.rec = null; emit('grabando');
    if (!montado) { devolverUsb(); soltarAudio(); }   /* (la toma terminó fuera de Grabar) */
  };
  /* con la pestaña escondida el navegador frena requestAnimationFrame: el cuadro se sigue dibujando con un reloj */
  G.fondo = setInterval(() => { if (document.hidden) forzarCuadro(performance.now()); }, 33);
  G.rec.start(1000); G.t0 = performance.now(); emit('grabando');
}
export function detener() { if (G.pistas) return detenerPistas(); G.rec?.stop(); }

/* ---- las 8 pistas: un AudioWorklet pasa cada canal a 16 bits (como llega por USB: sin perder nada) y el hilo principal lo
 * escribe en su WAV; el encabezado se escribe al final, cuando ya se sabe el largo ---- */
const TRABAJO = `class P extends AudioWorkletProcessor {
  constructor() { super(); this.n = 0; this.b = Array.from({ length: 8 }, () => new Int16Array(8192)); this.p = new Float32Array(8); this.vivo = true;
    this.port.onmessage = () => { this.manda(); this.vivo = false; this.port.postMessage('fin'); }; }
  manda() { if (!this.n) return; const c = this.b.map(x => x.slice(0, this.n)); this.port.postMessage({ c, p: this.p }, c.map(x => x.buffer)); this.n = 0; this.p = new Float32Array(8); }
  process(i) {
    if (!this.vivo) return false;
    const x = i[0], k = x && x.length ? x[0].length : 0;
    if (!k) return true;
    if (this.n + k > 8192) this.manda();
    for (let c = 0; c < 8; c++) {
      const s = x[c], d = this.b[c]; let pk = this.p[c];
      for (let j = 0; j < k; j++) { const v = s ? s[j] : 0, a = v < 0 ? -v : v; if (a > pk) pk = a; d[this.n + j] = Math.max(-32768, Math.min(32767, Math.round(v * 32768))); }
      this.p[c] = pk;
    }
    this.n += k;
    return true;
  }
}
registerProcessor('fntsmg-pistas', P);`;
function cabWav(bytes, sr) {
  const d = new DataView(new ArrayBuffer(44)), s = (o, x) => [...x].forEach((c, i) => d.setUint8(o + i, c.charCodeAt(0)));
  s(0, 'RIFF'); d.setUint32(4, 36 + bytes, true); s(8, 'WAVE'); s(12, 'fmt '); d.setUint32(16, 16, true); d.setUint16(20, 1, true); d.setUint16(22, 1, true);
  d.setUint32(24, sr, true); d.setUint32(28, sr * 2, true); d.setUint16(32, 2, true); d.setUint16(34, 16, true); s(36, 'data'); d.setUint32(40, bytes, true);
  return d.buffer;
}
const limpio = x => String(x).replace(/[\\/:*?"<>|]+/g, '-').trim();
const sello = () => { const d = new Date(), z = n => String(n).padStart(2, '0'); return `${d.getFullYear()}-${z(d.getMonth() + 1)}-${z(d.getDate())}-${z(d.getHours())}${z(d.getMinutes())}${z(d.getSeconds())}`; };
async function empezarPistas() {
  let raizDir, propia = true;
  try { raizDir = await showDirectoryPicker({ id: 'fntsmg-pistas', mode: 'readwrite', startIn: 'music' }); }
  catch (e) {
    if (e.name === 'AbortError') return;
    try { raizDir = await navigator.storage.getDirectory(); propia = false; } catch (e2) { aviso(t('rec.sinDisco'), { mal: true }); return; }
  }
  const carpeta = 'fntsmg-' + sello();
  try {
    const dir = await raizDir.getDirectoryHandle(carpeta, { create: true });
    const nombres = Array.from({ length: 8 }, (_, i) => limpio(`${i + 1}${E.pr ? ' ' + nombreMotor(motorActual(E.pr, i)) : ''}`) + '.wav');
    const archivos = await Promise.all(nombres.map(async nombre => { const fh = await dir.getFileHandle(nombre, { create: true }), w = await fh.createWritable(); await w.write(new ArrayBuffer(44)); return { nombre, fh, w, bytes: 0 }; }));
    await ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([TRABAJO], { type: 'text/javascript' })));
    const nodo = new AudioWorkletNode(ctx, 'fntsmg-pistas', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [1], channelCount: 8, channelCountMode: 'explicit', channelInterpretation: 'discrete' });
    const P = { nodo, archivos, carpeta, raiz: raizDir.name, propia, sr: ctx.sampleRate, cola: Promise.resolve(), mal: null, fin: null };
    picos = new Float32Array(8);
    nodo.port.onmessage = e => {
      if (e.data === 'fin') { P.fin?.(); return; }
      const { c, p } = e.data;
      for (let i = 0; i < 8; i++) picos[i] = Math.max(picos[i], p[i]);
      P.cola = P.cola.then(() => Promise.all(c.map((x, i) => { archivos[i].bytes += x.byteLength; return archivos[i].w.write(x); }))).catch(err => { P.mal = err; });
    };
    fuenteNodo.connect(nodo); nodo.connect(ctx.destination);
    G.pistas = P; G.t0 = performance.now(); emit('grabando');
  } catch (e) { console.warn('pistas', e); aviso(t('rec.sinDisco'), { mal: true }); }
}
async function detenerPistas() {
  const P = G.pistas; if (!P || P.parando) return;
  P.parando = true;
  await new Promise(ok => { P.fin = ok; P.nodo.port.postMessage('fin'); setTimeout(ok, 1500); });
  try { fuenteNodo?.disconnect(P.nodo); } catch (e) {}
  P.nodo.disconnect();
  await P.cola;
  await Promise.all(P.archivos.map(async a => { await a.w.write({ type: 'write', position: 0, data: cabWav(a.bytes, P.sr) }); await a.w.close(); }));
  const dur = (performance.now() - G.t0) / 1000;
  G.tomas.unshift({ pistas: P.archivos.map(a => ({ nombre: a.nombre, fh: a.fh })), nombre: P.carpeta, donde: P.propia ? P.raiz : null, dur, audio: true });
  G.pistas = null; picos = null; emit('grabando');
  if (P.mal) aviso(t('rec.sinDisco'), { mal: true });
}
async function bajarPistas(x) { for (const a of x.pistas) { bajarArchivo(a.nombre, await a.fh.getFile()); await new Promise(ok => setTimeout(ok, 300)); } }

const mmss = s => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`;

function dibujar() {
  if (!raiz) return;
  raiz.replaceChildren();
  const f = formato();
  const lienzo = h('canvas', { width: 720, height: 720 }); mostrarEn(lienzo);
  const reloj = h('span.reloj', {}, grabando() ? mmss((performance.now() - G.t0) / 1000) : '0:00');
  const nivel = h('i', { style: { background: 'var(--ok)', width: '0%' } });
  const barras = Array.from({ length: 8 }, () => h('i', { style: { background: 'var(--ok)', width: '0%' } }));
  const pico = a => { const x = new Float32Array(a.fftSize); a.getFloatTimeDomainData(x); let p = 0; for (const v of x) p = Math.max(p, Math.abs(v)); return p; };
  const pinta = (el, p) => { el.style.width = Math.min(100, p * 100) + '%'; el.style.background = p > 0.98 ? 'var(--rec)' : 'var(--ok)'; };
  const med = () => {
    medT = requestAnimationFrame(med);
    if (grabando()) reloj.textContent = mmss((performance.now() - G.t0) / 1000);
    if (analizador) pinta(nivel, pico(analizador));
    if (medidores) medidores.forEach((a, i) => pinta(barras[i], i < canales ? pico(a) : 0));
  };
  cancelAnimationFrame(medT); medT = requestAnimationFrame(med);
  const palAct = pref('paleta') || 'hueso';
  const hayNombres = entradas.some(d => d.label);
  const fuente = hayNombres ? h('select.sel', { 'aria-label': t('rec.audio'), onchange: e => { elegida = e.target.value; abrirAudio(); } },
    ...entradas.map(d => h('option', { value: d.deviceId, selected: d.deviceId === elegida }, (d.label || t('rec.entrada')) + (PISTA.test(d.label) ? ' · FM-1' : ''))),
    h('option', { value: 'nada', selected: elegida === 'nada' }, t('rec.sinAudio'))) : null;
  const hayFm = entradas.some(d => PISTA.test(d.label) && d.deviceId === elegida) && !!stream;
  const buscar = h('button.btn' + (stream ? '.g.mini' : ''), { disabled: buscando, onclick: () => buscarFm(true) }, icono('usb'), t(buscando ? 'rec.buscando' : stream ? 'rec.buscarOtraVez' : 'rec.buscarFm'));
  const queGraba = h('div.seg', { role: 'group', 'aria-label': t('rec.que') }, ...[['video', 'rec.modoVideo'], ['pistas', 'rec.modoPistas']].map(([m, k]) =>
    h('button', { 'aria-pressed': modo === m, disabled: grabando(), onclick: () => cambiarModo(m) }, t(k))));
  const medidor = !stream ? null : modo === 'pistas'
    ? h('div.pistas-med', { 'aria-hidden': 'true' }, ...barras.map((b, i) => h('div', {}, h('b', {}, i + 1), h('span', {}, E.pr ? nombreMotor(motorActual(E.pr, i)) : ''), h('div.medidor', {}, b))))
    : h('div.medidor', { 'aria-hidden': 'true' }, nivel);
  const nota = modo === 'pistas' ? t('rec.pistasTxt') : usbHay ? t('rec.audioMezcla') : hayFm ? t('rec.audioFm') : t('rec.audioOtro');
  raiz.append(
    cabeza(t('nav.grabar'), t('rec.eyebrow'), h('button.btn.g', { onclick: escenario }, icono('lleno'), t('rec.escenario'))),
    h('div.dos', {},
      h('div.escena', {}, lienzo),
      h('section.panel', {},
        h('div.fila', { style: { justifyContent: 'space-between' } }, reloj,
          grabando() ? h('button.btn.rec', { onclick: detener }, icono('parar'), t('rec.detener')) : h('button.btn.g.grabar', { disabled: modo === 'video' && !f, onclick: grabarONo }, icono('grabar'), t('rec.grabar'))),
        CON_PISTAS ? h('div', { style: { display: 'grid', gap: '8px' } }, h('h3', {}, t('rec.que')), queGraba) : null,
        h('div', { style: { display: 'grid', gap: '8px' } }, h('h3', {}, t('rec.audio')),
          hayFm ? h('div.fila', {}, h('span.pill', { 'data-e': 'conectado' }, h('i'), t('rec.felucca')), buscar) : buscar, fuente,
          medidor,
          audioMal ? h('div.banda.mal', { role: 'alert' }, h('p', {}, t(audioMal, { n: canales }))) : h('p.muted', {}, stream ? nota : t('rec.audioAyuda')),
          modo === 'video' && hayFm && usbHay === false ? h('p.muted', {}, t('rec.sinMezcla')) : null),
        modo === 'pistas' ? null : h('div', { style: { display: 'grid', gap: '6px' } }, h('h3', {}, t('rec.colores')),
          h('div.paletas', { role: 'group' }, ...Object.keys(PALETAS).map(p => h('button', { title: p, 'aria-label': p, 'aria-pressed': p === palAct, style: { background: `rgb(${PALETAS[p][1]})` }, onclick: () => { paleta(p); pref('paleta', p); dibujar(); } })))),
        h('p.muted', {}, modo === 'pistas' ? t('rec.formatoPistas') : f ? t('rec.formato', { f: f.startsWith('video/mp4') ? 'MP4' : 'WebM' }) : t('rec.sinGrabador')),
        !E.tr ? h('p.muted', {}, t('rec.sinAparato')) : null)),
    h('section.panel', {}, h('h3', {}, t('rec.liveTitulo')), h('p.muted', {}, t('rec.liveTxt')),   /* la plantilla de Live, siempre a la mano */
      h('ol.pasos-live', {}, ...[1, 2, 3, 4].map(k => h('li', {}, t('rec.live' + k)))),
      h('div', {}, h('a.btn.g.mini', { href: '/fm1/descargas/FNTSMG-1.als', download: 'FNTSMG-1.als' }, icono('bajar'), t('rec.liveBajar')))),
    ...(G.tomas.length ? [h('section.panel', {}, h('h3', {}, t('rec.tomas')), h('div.lista', {}, ...G.tomas.map(x => x.pistas ? h('div', {},
      h('span.nom', {}, x.nombre), h('span.muted.chico.sobra', {}, mmss(x.dur) + ' · ' + (x.donde ? t('rec.pistasEn', { d: x.donde }) : t('rec.pistas8'))),
      x.donde ? null : h('button.btn.mini', { onclick: () => bajarPistas(x) }, icono('bajar'), t('rec.bajar'))) : h('div', {},
      h('video', { src: x.url, controls: true, muted: true, playsinline: true, style: { width: '96px', height: '96px', background: '#000', borderRadius: '4px' } }),
      h('span.nom', {}, x.nombre), h('span.muted.chico.sobra', {}, mmss(x.dur) + (x.audio ? '' : ' · ' + t('rec.mudo'))),
      h('button.btn.mini', { onclick: () => bajarArchivo(x.nombre, x.blob) }, icono('bajar'), t('rec.bajar'))))))] : []));
}

/* ---- escenario: el visual a pantalla completa ---- */
export function escenario() {
  const c = h('canvas', { width: 1080, height: 1080 }), quitar = mostrarEn(c);
  const btn = h('button.btn', {}), reloj = h('span.reloj', { style: { color: '#F2EEE4' } });
  const pintar = () => { btn.className = grabando() ? 'btn rec' : 'btn g grabar'; btn.replaceChildren(icono(grabando() ? 'parar' : 'grabar'), t(grabando() ? 'rec.detener' : 'rec.grabar')); el.classList.toggle('graba', grabando()); };
  const salir = () => { quitar(); clearInterval(tick); offG(); removeEventListener('keydown', tecla); if (document.fullscreenElement) document.exitFullscreen?.(); el.remove(); };
  const el = h('div.escenario', { role: 'dialog', 'aria-label': t('rec.escenario') }, c,
    h('div.barra', {}, reloj, btn, h('button.btn.g', { onclick: () => document.fullscreenElement ? document.exitFullscreen() : el.requestFullscreen?.() }, icono('lleno'), t('rec.pantallaCompleta')),
      h('button.btn.g', { onclick: salir }, icono('x'), t('cerrar'))));
  btn.onclick = () => grabando() ? detener() : grabarONo();
  const tecla = e => { if (e.key === 'Escape' && !document.fullscreenElement) salir(); if (e.key === 'r' || e.key === 'R') btn.click(); };
  const tick = setInterval(() => { reloj.textContent = grabando() ? mmss((performance.now() - G.t0) / 1000) : ''; }, 250);
  let mt; const mostrar = () => { el.classList.add('mueve'); clearTimeout(mt); mt = setTimeout(() => el.classList.remove('mueve'), 3000); };
  el.addEventListener('pointermove', mostrar); el.addEventListener('pointerdown', mostrar);
  const offG = on('grabando', pintar);
  addEventListener('keydown', tecla);
  document.body.append(el); pintar(); mostrar();
}
