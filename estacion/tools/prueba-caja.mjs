// El cliente de la Estación contra el fg_box de verdad (el C del firmware, por tools/puente.c), sin aparato.
// Uso: estacion/tools/puente.sh  (compila el puente y corre esto)   o   node prueba-caja.mjs <puente>
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { Cliente, OBJ, PAG } from '../js/proto.js';
import { unpack, pack, registro, pasoVacio, unpackPista, F, off as O, NM } from '../js/proyecto.js';
import { MOTORES, E_SAMPLE, motoresDePista, fabrica, motorActual, tomarLugar, ponerMotor, objetivo, resolver } from '../js/meta.js';
import { codificar } from '../js/adpcm.js';
import { Esc } from '../js/proto.js';
import D from '../js/meta-datos.js';

const bin = process.argv[2];
if (!bin) { console.error('falta el puente'); process.exit(2); }
const p = spawn(bin, [], { stdio: ['pipe', 'pipe', 'inherit'] });
const tr = { onMensaje: () => {}, enviar: b => p.stdin.write(Buffer.from(b).toString('hex') + '\n') };
createInterface({ input: p.stdout }).on('line', l => { if (l !== '--' && l) tr.onMensaje(Uint8Array.from(Buffer.from(l, 'hex'))); });
const c = new Cliente(tr);
let n = 0;
const ok = (x, m) => { assert.ok(x, m); n++; console.log('  bien:', m); };

const info = await c.info();
ok(info.protocolo === 1 && info.formato === 13 && info.tamRanura === 8180 && info.trozo === 512, `INFO ${info.version}, ranura ${info.tamRanura}, TUYOS ${info.zona}`);
const pistas = await c.meta(0); ok(pistas.length === 8, 'META pistas: ' + pistas.join(' · '));
const id = n => MOTORES.findIndex(x => x.nombre === n), ACIDO = id('ÁCIDO'), C909 = id('CAJA 909');
const mod = await c.meta(1, 0); ok(mod.some(x => x.motor === E_SAMPLE && x.nombre === 'SAMPLE'), 'META modelos del bombo: ' + mod.filter(x => x.nombre).map(x => x.motor + ' ' + x.nombre).join(' · '));
{ const cj = await c.meta(1, 1), sy = await c.meta(1, 4);
  ok(cj.length === 16 && cj[1].motor === id('APLAUSO') && cj[1].nombre === '' && cj[5].motor === 255 && sy.length === 16 && sy[3].nombre === '' && sy[4].nombre === '',
    'META 1 (rev. 10): los 16 lugares con su motor; ' + cj.filter(x => x.nombre).length + ' en la caja, ' + sy.filter(x => x.nombre).length + ' sintes'); }
{ const mal = []; for (let t = 0; t < 8; t++) for (const x of await c.meta(1, t)) if (x.nombre && x.nombre !== MOTORES[x.motor]?.nombre) mal.push(t + ':' + x.motor + ' ' + x.nombre);
  ok(!mal.length, 'los nombres y números de motor del aparato son los de la tabla de la Estación' + (mal.length ? ': ' + mal.join(', ') : '')); }
ok((await c.meta(5, 2)).length === 0, 'TEXTURAS vacío');
{ const a = await c.algo(4, id('CUERDAS')), b = await c.algo(1, id('APLAUSO'));
  ok(a.motor === id('TABLA') && a.lugar === 11 && b.motor === id('PALMAS') && b.lugar === 4, `ALGO con uno que salió: CUERDAS → ${MOTORES[a.motor].nombre} (lugar ${a.lugar}), APLAUSO → ${MOTORES[b.motor].nombre} (lugar ${b.lugar})`);
  const pn = await c.meta(2, 4, PAG.EDIT, 0); ok(pn.map(x => x.nombre).join() === MOTORES[id('TABLA')].perillas.slice(0, 4).join(), 'perillas de TABLA como en la tabla de la Estación: ' + pn.map(x => x.nombre).join(' · '));
  await c.algo(4, id('SH')); await c.algo(1, id('CAJA')); }
const espera = ms => new Promise(r => { p.stdin.write(`t ${ms}\n`); setTimeout(r, 120); });
{ /* rev. 10: un proyecto con ÁCIDO en el BOMBO y CAJA 909 en SINTE B, contra el C de verdad */
  const antes = unpack(await c.leerObjeto(OBJ.PROYECTO, 0)), quiere = tomarLugar(antes, 0, ACIDO);
  const a = await c.algo(0, ACIDO);
  ok(a.motor === ACIDO && a.lugar === quiere, `ALGO: ÁCIDO en el BOMBO, lugar ${a.lugar} (la Estación esperaba ${quiere})`);
  const pe = [...await c.perillas(0, PAG.EDIT, 0), ...(await c.perillas(0, PAG.EDIT, 1)).slice(0, 3)];
  ok(pe.join() === fabrica(0, ACIDO).slice(0, 7).join(), 'ÁCIDO llega con sus perillas de fábrica: ' + pe.join(' '));
  ok((await c.meta(2, 0, PAG.ARP, 0)).map(x => x.nombre).join() === 'MODO,RITMO,OCTAVAS,SOSTENIDO' && (await c.meta(2, 0, PAG.EDIT, 2))[3].nombre === 'SALIDA', 'el BOMBO con ÁCIDO tiene ARP completo y envolvente con SALIDA');
  const b = await c.algo(5, C909);
  ok(b.motor === C909, `CAJA 909 en SINTE B (lugar ${b.lugar})`);
  ok((await c.meta(2, 5, PAG.ARP, 0)).map(x => x.nombre).join() === 'REPETIR NOTA,RITMO,,SOSTENIDO' && (await c.meta(3, 5, PAG.ARP, 0, 0, 1)) === 'SÍ' && (await c.meta(3, 5, PAG.ARP, 0, 0, 0)) === 'NO', 'SINTE B con CAJA 909: NOTE REPEAT SÍ/NO, sin OCTAVAS');
  ok((await c.perilla(5, PAG.ARP, 0, 0, 4)) === 1, 'NOTE REPEAT no pasa de SÍ'); await c.perilla(5, PAG.ARP, 0, 0, 0);
  ok(!(await c.meta(2, 5, PAG.EDIT, 2))[2].nombre, 'CAJA 909 en SINTE B no tiene SOSTÉN');
  const m1 = await c.meta(1, 0); ok(m1[a.lugar].motor === ACIDO && m1[a.lugar].nombre === 'ÁCIDO', 'META 1 del BOMBO: ÁCIDO en su lugar');
  ok((await c.meta(4, 0, a.lugar)).includes(MOTORES[ACIDO].presets[0].nombre), 'META 4: los presets de ÁCIDO en el BOMBO');
  ok((await c.meta(2, 0, PAG.GLO, 3))[0].nombre === 'SIDECHAIN' && (await c.perilla(0, PAG.GLO, 3, 0, 5)) === 5 && (await c.meta(3, 0, PAG.GLO, 3, 0, 8)) === 'NINGUNA', 'GLO pág. 4: SIDECHAIN de SINTE B, y NINGUNA');
  const b10 = await c.leerObjeto(OBJ.PROYECTO, 0), p10 = unpack(b10);
  ok(motorActual(p10, 0) === ACIDO && motorActual(p10, 5) === C909 && p10.song[F.duck_src] === 5 && pack(p10).every((v, i) => v === b10[i]), 'el proyecto del aparato trae ÁCIDO, CAJA 909 y el SIDECHAIN, y vuelve igual');
  ok(resolver(objetivo(0, PAG.ARP, 0, 2), p10)?.nombre === 'OCTAVAS' && !resolver(objetivo(5, PAG.ARP, 0, 2), p10), 'la Estación lee el mismo papel: ARP en el BOMBO, NOTE REPEAT en SINTE B');
  await c.perilla(0, PAG.GLO, 3, 0, 8);
  /* el espejo: el golpe del BOMBO trae al final su dibujo (4, sinte) */
  const pv = pr0 => { const x = pasoVacio(); x.v = pr0; return registro(x); };
  for (const i of [0, 4, 8, 12]) await c.paso(0, 0, i, pv(2));
  let g = null; const offg = c.onAviso((cmd, d) => { if (cmd === 1 && d[0] === 0) g = d; });
  await c.escucha(1); await c.transporte(0, 1); await espera(600); await c.transporte(0, 0); offg();
  for (const i of [0, 4, 8, 12]) await c.paso(0, 0, i, pv(0));
  ok(g && g.length === 12 && g[11] === 4, `GOLPE del espejo: el BOMBO con ÁCIDO se dibuja como sinte (${g && [...g].join(' ')})`);
  await c.algo(0, MOTORES.findIndex(x => x.nombre === 'BARRIDO')); await c.algo(5, id('DUB')); }
{ /* todos los motores en la CAJA: el lugar que da el aparato es el que calcula la Estación, y los nuevos llegan de fábrica */
  const l = motoresDePista(1), mal = [];
  ok(l.length === 26 && l[0] === id('CAJA'), `la CAJA tiene ${l.length} motores, los suyos primero`);
  for (const e of l) {
    const pr = unpack(await c.leerObjeto(OBJ.PROYECTO, 0)), quiere = tomarLugar(pr, 1, e), nuevo = pr.song[O.eng(1, quiere)] !== e;
    const r = await c.algo(1, e);
    if (r.motor !== e || r.lugar !== quiere) mal.push(`${MOTORES[e].nombre}: ${r.lugar} y no ${quiere}`);
    else if (nuevo) { const pe = [...await c.perillas(1, PAG.EDIT, 0), ...(await c.perillas(1, PAG.EDIT, 1)).slice(0, 3)];
      if (pe.join() !== fabrica(1, e).slice(0, 7).join()) mal.push(`${MOTORES[e].nombre}: perillas ${pe.join(' ')}`); }
  }
  ok(!mal.length, 'los 26 motores en la CAJA: mismo lugar que tomarLugar y perillas de fábrica' + (mal.length ? ': ' + mal.join(', ') : ''));
  await c.algo(1, id('CAJA')); }
const per = await c.meta(2, 4, PAG.EDIT, 0); ok(per.length === 4 && per[0].nombre, 'META perillas sinte A: ' + per.map(x => `${x.nombre}[${x.min}..${x.max}]`).join(' '));
ok(typeof await c.meta(3, 0, PAG.GLO, 0, 0, 120) === 'string', 'META valor');
{ /* 0.11: lo que dice la pantalla del aparato es lo mismo que escribe la Estación (EDIT pág. 3, FX pág. 3 y los filtros) */
  const { objetivo } = await import('../js/meta.js');
  const casos = [[4, PAG.EDIT, 2, 0, [0, 1, 40, 126]], [4, PAG.EDIT, 2, 1, [1, 63, 127]], [4, PAG.EDIT, 2, 2, [0, 64, 127]], [4, PAG.EDIT, 2, 3, [10, 127]],
    [0, PAG.EDIT, 2, 1, [30, 127]], [0, PAG.FX, 2, 0, [0, 7]], [0, PAG.FX, 2, 1, [0, 4]], [0, PAG.FX, 2, 2, [64]], [0, PAG.FX, 2, 3, [1, 3]],
    [2, PAG.ENV, 1, 0, [0, 30, 63, 64, 65, 100, 127]], [0, PAG.FX, 0, 3, [0, 40, 64, 90, 127]], [0, PAG.GLO, 3, 0, [0, 5, 7, 8]]];
  const mal = [];
  for (const [t, pg, sub, k, vs] of casos) for (const v of vs) {
    const ap = await c.meta(3, t, pg, sub, k, v), es = objetivo(t, pg, sub, k).fmt(v);
    if (ap !== es) mal.push(`${pg}/${sub}/${k}=${v}: aparato «${ap}», Estación «${es}»`);
  }
  ok(!mal.length, 'los textos de la envolvente, el gate y los filtros iguales en el aparato y la Estación' + (mal.length ? ': ' + mal.join('; ') : ''));
  const per3 = await c.meta(2, 0, PAG.EDIT, 2); ok(per3[0].nombre === 'ATAQUE' && per3[1].nombre === 'CAÍDA' && !per3[2].nombre, 'META perillas EDIT pág. 3 del bombo: ' + per3.map(x => x.nombre || '–').join(' '));
}
const pre = await c.meta(4, 4, 0); ok(pre.length > 3, `META presets (${pre.length}): ${pre.slice(0, 4).join(' · ')}…`);
const smp = await c.meta(5, 0); ok(smp.length && typeof smp[0].lugar === 'number', `META samples BOMBOS: ${smp.length}, primero ${smp[0].lugar} ${smp[0].nombre}`);
ok((await c.meta(6, 1)).length === 8, 'META escalas');
ok((await c.meta(6, 3, 4)).length >= 1, 'META destinos de LFO con pista');
ok((await c.perilla(0, PAG.ENV, 0, 0, 999)) === 127, 'PERILLA acota');
ok((await c.perillas(0, PAG.ENV, 0)).length === 4, 'PERILLAS');

/* el proyecto real: leerlo, abrirlo con proyecto.js y que vuelva idéntico */
const b = await c.leerObjeto(OBJ.PROYECTO, 0);
const pr = unpack(b);
ok(pack(pr).every((v, i) => v === b[i]) && pack(pr).length === b.length, `proyecto real (${b.length} B) ida y vuelta byte por byte`);
/* dos traslados pedidos a la vez (releer el proyecto mientras Sonido lee el banco): uno espera al otro, sin OCUPADO */
const [d1, d2] = await Promise.all([c.leerObjeto(OBJ.PROYECTO, 0), c.leerObjeto(OBJ.BANCO, 0)]);
ok(d1.length === b.length && d2[0] === 0x85, 'dos traslados a la vez: en fila, sin OCUPADO');
/* la persona gira una perilla en el aparato: llega CAMBIO (no propio) con el bit 0 */
let cam = null; const offc = c.onAviso((cmd, d, propio) => { if (cmd === 0x12 && !propio) cam = d; });
await c.escucha(2); p.stdin.write('k 3 4\n'); await new Promise(r => setTimeout(r, 400)); offc();
ok(cam && cam.que & 1 && cam.contador > 0, `CAMBIO al girar una perilla en el aparato: contador ${cam?.contador}, qué ${cam?.que}`);
/* HOLD = SOSTENER de cada sinte (ARP, perilla 4), también con el ARP apagado */
ok((await c.perilla(4, PAG.ARP, 0, 3, 1)) === 1 && (await c.perillas(4, PAG.ARP, 0))[3] === 1, 'HOLD: SOSTENER del sinte A prendido');
ok((await c.meta(2, 4, PAG.ARP, 0))[3].nombre === 'SOSTENIDO', 'META: la perilla se llama SOSTENER');
await c.perilla(4, PAG.ARP, 0, 3, 0);
/* 0.10: el sonido es de cada patrón. Se cambia el volumen del bombo en el patrón 4, y el patrón 1 conserva el suyo */
const correr = ms => new Promise(r => { p.stdin.write(`t ${ms}\n`); setTimeout(r, 120); });   /* que el audio del aparato procese el cambio */
await c.perilla(0, PAG.ENV, 0, 0, 100);
await c.transporte(1, 3); await correr(60); await c.perilla(0, PAG.ENV, 0, 0, 30); await correr(60);
await c.transporte(1, 0); await correr(60); const v1 = (await c.perillas(0, PAG.ENV, 0))[0];
await c.transporte(1, 3); await correr(60); const v4 = (await c.perillas(0, PAG.ENV, 0))[0];
ok(v1 === 100 && v4 === 30, `sonido por patrón: volumen del bombo ${v1} en el 1 y ${v4} en el 4`);
const pk = unpack(await c.leerObjeto(OBJ.PROYECTO, 0)); ok(pk.ver === 13 && pk.kits[0][72] === 100 && pk.kits[3][72] === 30, 'v13: los sonidos de cada patrón en el proyecto');
/* 0.11 e: TOCAR de DUB, EDIT subpágina 3 (solo con DUB) */
ok((await c.meta(2, 6, PAG.EDIT, 3)).every(x => !x.nombre), 'EDIT pág. 4 sin DUB: sin perillas');
const algo6 = motorActual(pk, 6);
await c.perilla(6, PAG.EDIT, 0, 4, 19);
ok((await c.meta(2, 6, PAG.EDIT, 3)).map(x => x.nombre).join() === 'MODO,VELOCIDAD,PATRÓN,INVERSIÓN', 'DUB: EDIT pág. 4 es TOCAR');
ok((await c.perilla(6, PAG.EDIT, 3, 0, 5)) === 5 && (await c.perilla(6, PAG.EDIT, 3, 3, 2)) === 2, 'TOCAR: MODO PULSO, INVERSIÓN 2.ª');
{ const q = unpack(await c.leerObjeto(OBJ.PROYECTO, 0)); ok(q.song[O.toca(6, 0)] === 5 && q.song[O.toca(6, 3)] === 2, 'v12: TOCAR en el proyecto'); }
await c.perilla(6, PAG.EDIT, 3, 0, 0); await c.perilla(6, PAG.EDIT, 3, 3, 0);
await c.perilla(6, PAG.EDIT, 0, 4, algo6);
await c.transporte(1, 0); await correr(60);
/* ARP: MODO 0 = NO y página 2 */
ok((await c.perilla(4, PAG.ARP, 0, 0, 2)) === 2 && (await c.perilla(4, PAG.ARP, 0, 0, 0)) === 0, 'ARP MODO 2 y luego NO');
ok((await c.meta(2, 4, PAG.ARP, 1)).map(x => x.nombre).join() === 'DURACIÓN,REPETIR,% AZAR,ACENTO', 'ARP página 2: DURACIÓN, REPETIR, % AZAR, ACENTO');
/* PASO con locks y automatización, leído de vuelta con PISTA */
const s = pasoVacio(); s.v = 2; s.p = 60; s.r = 3; s.u = -2; s.lk[1] = 90; s.lk[9] = 20; s.au = [[2, 70]];
await c.paso(3, 4, 5, registro(s));
const pi = await c.leerPista(3, 4), [tk] = unpackPista(pi.bytes, 0), x = tk.st[5];
ok(x.v === 2 && x.p === 60 && x.r === 3 && x.u === -2 && x.lk[1] === 90 && x.lk[9] === 20 && x.au[0]?.[1] === 70, 'PASO y PISTA: locks, probabilidad, ratchet, micro y automatización');
/* escribir el proyecto cambiado y releerlo */
pr.song[F.bpm] = 97; pr.pats[2][1].st[3].v = 1;
await c.escribirObjeto(OBJ.PROYECTO, 0, pack(pr));
const pr2 = unpack(await c.leerObjeto(OBJ.PROYECTO, 0));
ok(pr2.song[F.bpm] === 97 && pr2.pats[2][1].st[3].v === 1, 'proyecto escrito por la app');
/* ranuras */
await c.escribirObjeto(OBJ.RANURA, 6, pack(pr2));
const lr = await c.lista(OBJ.RANURA); ok(lr.length === 17 && lr[6].largo > 0, 'ranura 6 escrita, LISTA de 17');
/* banco */
const bk = await c.leerObjeto(OBJ.BANCO, 0); ok(bk[0] === 0x85, `banco v5 (${bk[1]} sonidos)`);
const nb = Uint8Array.from([0x83, 1, 4, 1, ...new TextEncoder().encode('PRUEBA'), 0, 0, 0, 0, 0, 40, 30, 110, 90, 60, 100, 40, 64]);
await c.escribirObjeto(OBJ.BANCO, 0, nb);
ok((await c.lista(OBJ.BANCO))[0] === 'PRUEBA', 'banco escrito y listado');
await c.nombre(0, 'OTRO'); ok((await c.lista(OBJ.BANCO))[0] === 'OTRO', 'NOMBRE');
{ const r = await c.leerObjeto(OBJ.BANCO, 0); ok(r[0] === 0x85 && r[2] === 4 && r[3] === 14, 'banco v3 escrito: el lugar 1 de SINTE A pasa a ÁCIDO (14)'); }
/* un sample codificado aquí */
const y = Int16Array.from({ length: 6400 }, (_, i) => Math.round(Math.exp(-i / 900) * 20000 * Math.sin(i / 9)));
const a = codificar(y);
await c.escribirObjeto(OBJ.SAMPLE, 2, a, { nombre: 'APP', extra: new Esc().u21(44100).u21(y.length).u7(60).u7(0).u21(0).u21(0).b });
const ls = await c.lista(OBJ.SAMPLE), e = ls.samples.find(z => z.indice === 2);
ok(e && e.nombre === 'APP' && e.muestras === 6400 && e.bytes === a.length, `sample: LISTA ${e?.nombre} ${e?.muestras} muestras, libre ${ls.libre}`);
const tu = await c.meta(5, 3); ok(tu.some(z => z.lugar === 98 && z.nombre === 'APP'), 'META TUYOS: lugar 98');
const back = await c.leerObjeto(OBJ.SAMPLE, 2); ok(back.every((v, i) => v === a[i]), 'el sample vuelve igual');
/* transporte y ajuste */
await c.transporte(0, 1);
/* el espejo: con ESCUCHA, ESTADO trae al final el paso de cada pista y «tocando» (74 bytes de F0 a F7) */
let est = null; const off = c.onAviso((cmd, d) => { if (cmd === 2) est = d; });
await c.escucha(1); p.stdin.write('t 400\n'); await new Promise(r => setTimeout(r, 300)); off();
ok(est && est.length + 6 === 74 && est[67] === 1 && [...est.subarray(59, 67)].some(v => v !== 127), `ESTADO de ${est && est.length + 6} bytes, tocando ${est?.[67]}, pasos ${est && [...est.subarray(59, 67)].join(' ')}`);
await assert.rejects(c.escribirObjeto(OBJ.RANURA, 7, pack(pr2)), err => err.codigo === 'TOCANDO'); n++; console.log('  bien: escribir tocando = TOCANDO');
await c.transporte(0, 0);
ok((await c.ajuste(0, 2)) === 2, 'AJUSTE idioma português');
ok((await c.meta(0)).join() !== pistas.join(), 'META pistas en portugués: ' + (await c.meta(0)).join(' · '));
await c.ajuste(0, 0);
await assert.rejects(c.leerObjeto(OBJ.RANURA, 12), err => err.codigo === 'VACIO'); n++; console.log('  bien: ranura vacía = VACIO');
{ /* PISTA LLENA: cada patrón con otro motor en el BOMBO hasta usar los 16 lugares; el 17.º no cabe y nada cambia */
  const l = motoresDePista(0);
  for (let q = 0; q < 16; q++) { await c.transporte(1, q); await espera(60); await c.algo(0, l[q]); }
  const antes = await c.leerObjeto(OBJ.PROYECTO, 0);
  await assert.rejects(c.algo(0, l[16]), e => e.codigo === 'NO_CABE'); n++; console.log('  bien: el 17.º motor en el BOMBO = NO_CABE');
  const des = await c.leerObjeto(OBJ.PROYECTO, 0), pd = unpack(des);
  ok(des.every((v, i) => v === antes[i]) && new Set(pd.kits.map(k => k[0])).size === NM, 'PISTA LLENA: los 16 lugares en uso, el proyecto no cambia'); }
console.log(`todo bien: ${n} pruebas contra el fg_box real`);
p.stdin.end(); process.exit(0);
