// Prueba de la capa de datos sin navegador: el cliente contra el FM-1 de demostración, por el protocolo completo.
// Uso: node estacion/tools/prueba.mjs
import assert from 'node:assert/strict';
import { Cliente, OBJ, PAG, pack7, unpack7, crc32 } from '../js/proto.js';
import { TransporteDemo } from '../js/midi.js';
import { AparatoDemo, ejemplo } from '../js/aparato-demo.js';
import { pack, unpack, registro, leerRegistro, pasoVacio, F, off, DEFMAP, NM } from '../js/proyecto.js';
import { MOTORES, E_SAMPLE, motoresDePista, fabrica, tocaNotas, esRel, motorActual, objetivo, resolver, tomarLugar, acomoda } from '../js/meta.js';
import { codificar, decodificar } from '../js/adpcm.js';

let n = 0;
const ok = (c, m) => { assert.ok(c, m); n++; };

/* empaque 7 en 8 y CRC */
const rnd = Uint8Array.from({ length: 512 }, () => Math.random() * 256 | 0);
ok(pack7(rnd).length === 586, '512 empacados = 586');
ok(unpack7(pack7(rnd)).every((v, i) => v === rnd[i]), 'pack7 ida y vuelta');
ok(crc32(new TextEncoder().encode('123456789')) === 0xCBF43926, 'crc32 de zlib');

/* registro de paso */
const s = pasoVacio(); s.v = 2; s.c = 3; s.p = 40; s.r = 3; s.u = -5; s.lk[0] = 70; s.lk[9] = 10; s.au = [[1, 90], [6, 3]];
const [s2] = leerRegistro(registro(s), 0);
ok(JSON.stringify({ ...s2, lk: [...s2.lk] }) === JSON.stringify({ ...s, lk: [...s.lk] }), 'registro ida y vuelta');

/* proyecto */
const pr = ejemplo(), b = pack(pr);
ok(b[4] === 13 && b[6] + b[7] * 256 === 6936 && b.length > 3200 && b.length < 5200, 'tamaño del proyecto v13 ' + b.length);
ok(unpack(b).kits[1][4] === 6 && unpack(b).kits[0][4] !== 6, 'v10: cada patrón trae su sonido');
{ const m = unpack(b); m.song[off.eng(5, 3)] = 2; m.song[F.duck_src] = 255; m.song[off.arp(0, 1)] = 3; m.kits[2][273 + 1] = 2;
  const r = unpack(pack(m));
  ok(r.song[off.eng(5, 3)] === 2 && r.song[off.eng(5, 4)] === DEFMAP[5][4] && r.song[F.duck_src] === 255, 'v10: el motor de cada lugar y la fuente del SIDECHAIN');
  ok(r.kits[2][274] === 2 && r.kits[1][274] !== 2 && r.kits[r.song[F.cur] % 16][274] === 3, 'v10: el ARP de las pistas 1–4 en el sonido de cada patrón');
  const v9 = unpack(pack(m)); v9.ver = 9; const b9 = pack(v9), r9 = unpack(b9);
  ok(b9[4] === 9 && b9[6] + b9[7] * 256 === 6724 && pack(r9).every((v, i) => v === b9[i]), 'v9 ida y vuelta');
  ok(r9.song[off.eng(5, 3)] === DEFMAP[5][3] && r9.song[F.duck_src] === 0 && r9.song[F.arp2 + 31] === v9.song[F.arp2 + 31], 'v9 a v10: los motores de siempre'); }
{ const m = unpack(b); m.song.set([20, 60, 90, 40], off.env(5, 0)); m.song.set([3, 4, 100, 2], F.gate); m.kits[2][305 + 4 * 5 + 1] = 33;
  const r = unpack(pack(m));
  ok([...r.song.subarray(off.env(5, 0), off.env(5, 4))].join() === '20,60,90,40' && [...r.song.subarray(F.gate, F.gate + 4)].join() === '3,4,100,2', 'v11: la envolvente y el gate');
  ok(r.kits[2][305 + 21] === 33 && r.kits[1][305 + 21] !== 33, 'v11: la envolvente en el sonido de cada patrón');
  const v10 = unpack(pack(m)); v10.ver = 10; const b10 = pack(v10), r10 = unpack(b10);
  ok(b10[4] === 10 && b10[6] + b10[7] * 256 === 6852 && pack(r10).every((v, i) => v === b10[i]), 'v10 ida y vuelta');
  ok(r10.song[off.env(5, 1)] === 127 && r10.song[F.gate] === 0 && r10.kits[2][305 + 21] === 127 && r10.song[F.duck_src] === m.song[F.duck_src], 'v10 a v11: envolvente y gate de fábrica'); }
{ const m = unpack(b); m.song.set([5, 48, 2, 2], off.toca(6, 0)); m.kits[3][337 + 4 * 6 + 3] = 4;
  const r = unpack(pack(m));
  ok([...r.song.subarray(off.toca(6, 0), off.toca(6, 4))].join() === '5,48,2,2' && r.kits[3][337 + 27] === 4 && r.kits[1][337 + 27] === 0, 'v12: TOCAR en la canción y en el sonido de cada patrón');
  const v11 = unpack(pack(m)); v11.ver = 11; const b11 = pack(v11), r11 = unpack(b11);
  ok(b11[4] === 11 && b11[6] + b11[7] * 256 === 6888 && pack(r11).every((v, i) => v === b11[i]), 'v11 ida y vuelta');
  ok([...r11.song.subarray(off.toca(6, 0), off.toca(6, 4))].join() === '0,40,0,0' && r11.kits[3][337 + 27] === 0 && r11.song[off.env(5, 0)] === m.song[off.env(5, 0)], 'v11 a v12: TOCAR de fábrica'); }
{ const m = unpack(b); m.song[F.fxsel + 2] = 17; m.song[F.fxsel + 15] = 16;
  const r = unpack(pack(m));
  ok(r.song[F.fxsel + 2] === 17 && r.song[F.fxsel + 15] === 16 && r.song[F.fxsel + 3] === 3, 'v13: los FX de cada blanca viajan');
  const v12 = unpack(pack(m)); v12.ver = 12; const b12 = pack(v12), r12 = unpack(b12);
  ok(b12[4] === 12 && b12[6] + b12[7] * 256 === 6920 && pack(r12).every((v, i) => v === b12[i]), 'v12 ida y vuelta');
  ok(r12.song[F.fxsel + 2] === 2 && r12.song[F.fxsel + 15] === 15 && [...r12.song.subarray(off.toca(6, 0), off.toca(6, 4))].join() === [...m.song.subarray(off.toca(6, 0), off.toca(6, 4))].join(), 'v12 a v13: los 16 FX de siempre, TOCAR se queda'); }
{ const v8 = unpack(b); v8.ver = 8; const b8 = pack(v8), r = unpack(b8);
  ok(b8[4] === 8 && b8[6] + b8[7] * 256 === 6084 && pack(r).every((v, i) => v === b8[i]), 'v8 ida y vuelta');
  const igual = (o, n) => [...Array(n)].every((_, i) => r.song[o + i] === v8.song[o + i]);
  ok(igual(off.p(4, 0, 0), 8 * 11) && igual(F.mix, F.hand - F.mix) && igual(F.has_edited, F.arp2 + 32 - F.has_edited), 'v8 a v9: perillas y campos en su lugar'); }
{ const v7 = unpack(b); v7.ver = 7; const b7 = pack(v7); ok(b7[4] === 7 && pack(unpack(b7)).every((v, i) => v === b7[i]), 'v7 (0.9) ida y vuelta'); }
ok(pack(unpack(b)).every((v, i) => v === b[i]), 'proyecto ida y vuelta');

/* ADPCM */
const x = Int16Array.from({ length: 1000 }, (_, i) => Math.round(Math.sin(i / 7) * 20000));
const a = codificar(x);
ok(a.length === Math.ceil(1000 / 64) * 36, 'ADPCM: 36 bytes por bloque');
const y = decodificar(a, 1000), err = x.reduce((m, v, i) => i < 128 ? m : Math.max(m, Math.abs(v - y[i])), 0);
ok(err < 3000, 'ADPCM decodifica cerca: ' + err);

/* el protocolo contra el aparato de demostración */
const ap = new AparatoDemo(); await ap.iniciar();
const tr = new TransporteDemo(ap), c = new Cliente(tr); await tr.conectar();
const info = await c.info();
ok(info.protocolo === 1 && info.pasos === 32 && info.trozo === 512 && /0\.11/.test(info.version) && info.formato === 13, 'INFO ' + info.version);
ok((await c.meta(0)).length === 8, 'META pistas');
/* rev. 10: los motores por su número en el catálogo (#12) */
const id = n => MOTORES.findIndex(x => x.nombre === n), ACIDO = id('ÁCIDO'), C909 = id('CAJA 909');
{ const ms = await c.meta(1, 4); ok(ms.length === 16 && ms[8].motor === E_SAMPLE && ms[8].nombre === 'SAMPLE' && ms[3].motor === id('CUERDAS') && ms[3].nombre === '' && ms[15].nombre === 'ÓRGANO', 'META 1: los 16 lugares con su motor; los que salieron sin nombre'); }
{ const a = await c.algo(4, id('CUERDAS')), b = await c.algo(1, id('APLAUSO'));
  ok(a.motor === id('TABLA') && a.lugar === 11 && b.motor === id('PALMAS') && b.lugar === 4, 'ALGO: CUERDAS pasa a TABLA y APLAUSO a PALMAS'); }
await c.algo(4, ACIDO); await c.algo(1, id('PALMAS'));
ok(Array.from({ length: 8 }, (_, t) => motoresDePista(t)).every(l => l.length === 26 && new Set(l).size === 26 && !l.some(x => MOTORES[x].sale != null)), 'ALGO recorre 26 motores en cada pista');
ok(motoresDePista(0).slice(0, 5).map(x => MOTORES[x].nombre).join() === 'BARRIDO,IMPACTO,MEMBRANA,SAMPLE,CAJA' && motoresDePista(5).slice(12, 15).map(x => MOTORES[x].nombre).join() === 'RESONADOR,SAMPLE,BARRIDO'
  && motoresDePista(3).slice(0, 5).map(x => MOTORES[x].nombre).join() === 'GOTA,CHATARRA,PARCHE,PLACA,SAMPLE', 'en el orden del aparato: su familia (SAMPLE al final), luego bombo, caja, metal, perc y sinte');
{ /* un proyecto con ÁCIDO en el BOMBO y CAJA 909 en SINTE B */
  const antes = unpack(await c.leerObjeto(OBJ.PROYECTO, 0)), espera = tomarLugar(antes, 0, ACIDO);
  const a = await c.algo(0, ACIDO);
  ok(a.motor === ACIDO && a.lugar === espera && a.lugar >= 4 && ap.pr.song[F.model] === a.lugar && ap.pr.song[off.eng(0, a.lugar)] === ACIDO, `ALGO: ÁCIDO en el BOMBO, en el lugar libre ${a.lugar}, el que espera la Estación`);
  const pe = [...await c.perillas(0, PAG.EDIT, 0), ...(await c.perillas(0, PAG.EDIT, 1)).slice(0, 3)];
  ok(pe.join() === MOTORES[ACIDO].fabrica.slice(0, 7).join(), 'llega con sus perillas de fábrica: ' + pe.join(' '));
  ok((await c.meta(2, 0, PAG.ARP, 0)).map(x => x.nombre).join() === 'MODO,RITMO,OCTAVAS,SOSTENIDO' && (await c.meta(2, 0, PAG.EDIT, 2))[3].nombre === 'SALIDA', 'el BOMBO con ÁCIDO tiene ARP y envolvente con SALIDA');
  const b = await c.algo(5, C909);
  ok(b.motor === C909 && ap.pr.song[off.eng(5, b.lugar)] === C909 && b.lugar !== 6, `CAJA 909 en SINTE B (lugar ${b.lugar})`);
  ok((await c.meta(2, 5, PAG.ARP, 0)).map(x => x.nombre).join() === 'REPETIR NOTA,RITMO,,SOSTENIDO' && (await c.meta(3, 5, PAG.ARP, 0, 0, 1)) === 'SÍ', 'SINTE B con CAJA 909: NOTE REPEAT (SÍ o NO), sin octavas');
  ok((await c.perilla(5, PAG.ARP, 0, 0, 4)) === 1 && ap.pr.song[F.arp_on] >> 5 & 1, 'NOTE REPEAT llega hasta SÍ y prende');
  await c.perilla(5, PAG.ARP, 0, 0, 0);
  ok(!(await c.meta(2, 5, PAG.EDIT, 2))[2].nombre && (await c.meta(3, 5, PAG.EDIT, 0, 0, 70)) === '70', 'sin SOSTÉN y TONO en número, no en nota');
  const m1 = await c.meta(1, 0); ok(m1[a.lugar].motor === ACIDO && m1[a.lugar].nombre === 'ÁCIDO' && m1[0].motor === 0 && m1[15].motor === 255, 'META 1 del BOMBO: ÁCIDO en su lugar, los vacíos con 255');
  ok((await c.meta(4, 0, a.lugar)).includes(MOTORES[ACIDO].presets[0].nombre), 'META 4: los presets de ÁCIDO en el BOMBO');
  /* GLO pág. 4: la fuente del SIDECHAIN */
  ok((await c.meta(2, 0, PAG.GLO, 3)).map(x => x.nombre).join() === 'SIDECHAIN,,,' && (await c.perilla(0, PAG.GLO, 3, 0, 5)) === 5 && ap.pr.song[F.duck_src] === 5, 'GLO pág. 4: el SIDECHAIN sale de SINTE B');
  ok((await c.meta(3, 0, PAG.GLO, 3, 0, 8)) === 'NINGUNA' && (await c.perilla(0, PAG.GLO, 3, 0, 99)) === 8 && ap.pr.song[F.duck_src] === 255, 'y de NINGUNA');
  await c.perilla(0, PAG.GLO, 3, 0, 0);
  /* el proyecto: la Estación lo lee con el papel de cada motor */
  const b10 = await c.leerObjeto(OBJ.PROYECTO, 0), p10 = unpack(b10);
  ok(motorActual(p10, 0) === ACIDO && motorActual(p10, 5) === C909 && pack(p10).every((v, i) => v === b10[i]), 'el proyecto trae ÁCIDO en el BOMBO y CAJA 909 en SINTE B, y vuelve igual');
  ok(tocaNotas(0, ACIDO) && esRel(0, ACIDO) && !tocaNotas(5, C909) && tocaNotas(2, E_SAMPLE) && !esRel(2, E_SAMPLE) && esRel(6, E_SAMPLE), 'el papel es del motor: ÁCIDO toca notas en el BOMBO, CAJA 909 es golpe en SINTE B, SAMPLE toca notas en todas');
  ok(resolver(objetivo(0, PAG.ARP, 0, 2), p10)?.nombre === 'OCTAVAS' && !resolver(objetivo(5, PAG.ARP, 0, 2), p10) && resolver(objetivo(5, PAG.ARP, 0, 0), p10).fmt(1) === 'SÍ', 'la Estación: ARP en el BOMBO, NOTE REPEAT en SINTE B');
  /* el espejo: el golpe del BOMBO se dibuja como sinte (al final, 4) con el lugar de ÁCIDO en los sintes */
  let g = null; const offg = c.onAviso((cmd, d) => { if (cmd === 1 && d[0] === 0) g = d; });
  await c.escucha(1); await c.transporte(0, 1); await new Promise(r => setTimeout(r, 400)); await c.transporte(0, 0); offg();
  ok(g && g.length === 12 && g[11] === 4 && g[1] === 1, `GOLPE del espejo: el BOMBO se dibuja como sinte (${g && [...g].join(' ')})`);
  await c.algo(0, id('BARRIDO')); await c.algo(5, id('DUB')); }
ok((await c.meta(5, 2)).length === 0, 'TEXTURAS vacío');
const per = await c.meta(2, 4, PAG.EDIT, 0); ok(per[0].nombre && per.length === 4, 'META perillas ' + per.map(p => p.nombre));
ok((await c.meta(3, 5, PAG.GLO, 0, 0, 120)) === '120 BPM', 'META valor');
ok((await c.perilla(4, PAG.EDIT, 2, 1, 40)) === 40 && ap.pr.song[off.env(4, 1)] === 40, 'EDIT pág. 3: CAÍDA del SINTE A');
await c.perilla(4, PAG.EDIT, 2, 1, 127);
ok((await c.perilla(2, PAG.FX, 2, 0, 5)) === 5 && ap.pr.song[F.gate] === 5, 'FX pág. 3: GATE PATRÓN 5');
await c.perilla(2, PAG.FX, 2, 0, 0);
{ let mal = false; try { await c.perilla(0, PAG.EDIT, 2, 2, 50); } catch { mal = true; } ok(mal, 'la percusión no tiene SOSTÉN'); }
const smk = await c.meta(5, 0); ok(smk[0].lugar === 0 && smk[0].nombre === 'TECHNO', 'META samples con lugar');
const smc = await c.meta(5, 1); ok(smc[0].lugar === 24, 'META samples: SNARES empiezan en 24');
ok((await c.meta(6, 3, 4)).length === 7, 'META destinos de LFO con pista');
const pe = await c.meta(2, 0, PAG.EDIT, 1); ok(pe[3].nombre === 'AZAR', 'EDIT 2.ª página, 4.ª perilla = AZAR');
await c.algo(0, E_SAMPLE);
const ps = await c.meta(2, 0, PAG.EDIT, 0); ok(ps[0].nombre === 'AFINACIÓN' && ps[0].min === 40 && ps[0].max === 88 && ['BOMBOS', 'SNARES', 'TEXTURAS', 'TUYOS'].includes(ps[1].nombre), 'SAMPLE: AFINACIÓN 40..88, luego la perilla con el nombre del banco');
ok((await c.perilla(0, PAG.EDIT, 0, 1, 20)) === 9, 'SAMPLE en lugar vacío baja al más cercano con sample');
ok((await c.perilla(0, PAG.GLO, 0, 0, 999)) === 200, 'PERILLA acota');
ok((await c.perillas(0, PAG.GLO, 0))[0] === 200, 'PERILLAS');
await c.paso(0, 2, 5, registro(s));
const pi = await c.leerPista(0, 2);
ok(pi.bytes.at(-1) === 0xFF && pi.golpes === 0 && pi.rotar === 0 && pi.bytes[0] >= 1, 'PISTA leer: euclidiano primero, pista empacada al final');
const pb = await c.leerObjeto(OBJ.PROYECTO, 0);
const lp = unpack(pb); ok(lp.pats[0][2].st[5].r === 3 && lp.song[F.bpm] === 200, 'traslado: proyecto leído con el paso nuevo');
/* sonido por patrón (0.10): el patrón 2 tiene el sinte A en DUB */
await c.transporte(1, 1); ok((await c.perillas(4, PAG.EDIT, 0)).length === 4 && unpack(await c.leerObjeto(OBJ.PROYECTO, 0)).song[F.model + 4] === 6, 'al entrar al patrón 2 su sonido pasa a la canción');
await c.transporte(1, 0);
ok((await c.perilla(4, PAG.ARP, 0, 0, 3)) === 3 && unpack(await c.leerObjeto(OBJ.PROYECTO, 0)).song[F.arp_on] >> 4 & 1, 'ARP MODO 3 prende el arpegiador');
ok((await c.perilla(4, PAG.ARP, 0, 0, 0)) === 0 && !(unpack(await c.leerObjeto(OBJ.PROYECTO, 0)).song[F.arp_on] >> 4 & 1), 'ARP MODO NO lo apaga');
ok((await c.meta(2, 4, PAG.ARP, 1))[1].nombre === 'REPETIR', 'ARP página 2');
await c.escribirObjeto(OBJ.RANURA, 5, pb);
ok((await c.lista(OBJ.RANURA))[5].largo === pb.length, 'ranura escrita');
await c.transporte(0, 1);
await assert.rejects(c.escribirObjeto(OBJ.RANURA, 6, pb), e => e.codigo === 'TOCANDO'); n++;
await c.transporte(0, 0);
await c.escribirObjeto(OBJ.SAMPLE, 0, a, { nombre: 'SENO', extra: [0xAC, 0x58, 0x02, 0x68, 0x07, 0, 60, 0, 0, 0, 0, 0, 0, 0] });
const ls = await c.lista(OBJ.SAMPLE); ok(ls.samples[0].nombre === 'SENO' && ls.libre < 136 * 1024, 'sample escrito y listado');
ok((await c.meta(5, 3))[0].lugar === 96, 'TUYOS 1 es el lugar 96');
await assert.rejects(c.leerObjeto(OBJ.RANURA, 9), e => e.codigo === 'VACIO'); n++;
const big = new Uint8Array(140 * 1024);
await assert.rejects(c.escribirObjeto(OBJ.SAMPLE, 1, big, { nombre: 'X', extra: new Array(14).fill(0) }), e => e.codigo === 'NO_CABE'); n++;
/* PISTA LLENA: cada patrón usa otro motor en el BOMBO hasta ocupar los 16 lugares; el 17.º no cabe y nada cambia */
{ const l = motoresDePista(0);
  for (let p = 0; p < 16; p++) { await c.transporte(1, p); await c.algo(0, l[p]); }
  const antes = pack(ap.pr);
  await assert.rejects(c.algo(0, l[16]), e => e.codigo === 'NO_CABE'); n++;
  ok(pack(ap.pr).every((v, i) => v === antes[i]) && new Set(ap.pr.kits.map(k => k[0])).size === NM, 'PISTA LLENA: los 16 lugares en uso, nada cambia');
  await c.transporte(1, 0); }
{ /* 0.11 d: la ESCALA de GLO acomoda lo que suena (como fg_seq_snap) y la perilla NOTA dice la nota que suena */
  ok(acomoda(1, 0, 16) === 15 && acomoda(1, 0, 18) === 17 && acomoda(0, 0, 16) === 16 && acomoda(1, 2, 16) === 16 && acomoda(1, 5, 64 - 4 + 5) === 65, 'ESCALA: E en C menor baja a D#, CROMÁTICA no mueve, F menor');
}
ap.detener();
console.log('bien:', n, 'pruebas');
process.exit(0);
