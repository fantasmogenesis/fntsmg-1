// Las perillas que tienen forma se dibujan: la caída, el ataque, el barrido de afinación, la onda, el filtro y su
// resonancia. Las mismas cuentas que fg_box_draw.c (shape_y), para que la Estación y el aparato dibujen la misma curva.
// curva(tipo, v, texto)(t): t de 0 a 1 (izquierda a derecha) -> altura de 0 (abajo) a 1 (arriba). v: la perilla, de 0 a 1.

const TIPO = { 'CAÍDA': 'caida', 'LIBERACIÓN': 'caida', 'ATAQUE': 'ataque', 'BARRIDO': 'barrido', 'ONDA': 'onda', 'FILTRO': 'filtro', 'RESONANCIA': 'res' };
const ONDAS = ['SENO', 'TRIÁNGULO', 'SIERRA', 'CUADRADA', 'AZAR'];
export const tipoForma = nombre => TIPO[nombre] || null;

const cubo = u => { u = Math.max(0, Math.min(1, u)); return (1 - u) ** 3; };
const seno = p => { const q = (p % 1) * 2, m = q % 1; return (q < 1 ? 1 : -1) * 4 * m * (1 - m); };   /* (medio ciclo, parábola) */
const azar = i => { let x = (i * 2654435761) >>> 0; x ^= x >>> 15; x = Math.imul(x, 2246822519) >>> 0; return (x >>> 24) / 255; };

export function curva(tipo, v, texto = '') {
  const lim = y => Math.max(0, Math.min(1, y));
  switch (tipo) {
    case 'caida': {                                 /* ataque corto y la cola; «SIN CAÍDA» se queda arriba */
      const L = 0.08 + 0.92 * v, sin = /^SIN/.test(texto);
      return t => t < 0.04 ? t / 0.04 : sin ? 1 : cubo((t - 0.04) / L);
    }
    case 'ataque': {
      const A = 0.02 + 0.45 * v;
      return t => t < A ? t / A : cubo((t - A) / 0.5);
    }
    case 'barrido': {                               /* la afinación que baja: de arriba al tono */
      const L = 0.06 + 0.6 * v;
      return t => 0.15 + 0.85 * cubo(t / L);
    }
    case 'onda': {                                  /* dos ciclos; «SIERRA·CUAD» dibuja la primera */
      const w = ONDAS.findIndex(o => texto.startsWith(o));
      if (w < 0) return null;
      return t => {
        const p = (t * 2) % 1;
        return w === 0 ? 0.5 + 0.44 * seno(p) : w === 1 ? (p < 0.5 ? 0.06 + 1.76 * p : 0.94 - 1.76 * (p - 0.5))
          : w === 2 ? 0.06 + 0.88 * p : w === 3 ? (p < 0.5 ? 0.92 : 0.08) : 0.1 + 0.8 * azar(Math.floor(t * 12));
      };
    }
    case 'filtro': case 'res': {                    /* pasa bajos: plano, el pico de la resonancia en el corte, y cae */
      const fc = 0.1 + 0.8 * (tipo === 'filtro' ? v : 0.55), q = tipo === 'res' ? v : 0.35;
      return t => { const x = t - fc, pico = q * 0.36 / (1 + (x / 0.045) ** 2); return lim(0.6 + pico - (x > 0 ? 3.2 * x : 0)); };
    }
  }
  return null;
}

/* los puntos de la curva en un SVG de w×h (línea de 2 px, piso abajo) */
export function puntos(f, w, h) {
  const p = [];
  for (let x = 0; x <= w; x += 2) p.push(`${x},${(h - 2 - f(x / w) * (h - 4)).toFixed(1)}`);
  return p.join(' ');
}
