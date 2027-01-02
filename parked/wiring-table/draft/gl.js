// The light: every line, dark face and glow of a frame goes into one list in the order it is painted, and is drawn in one call.
// A line is a quad that carries its own distance, so that it is sharp in the middle and glows at the edge at any size. MIT, (c) 2026 Evan (ewlusky)
class Light {
  constructor(cv) {
    const g = this.g = cv.getContext('webgl2', { alpha: false, antialias: false, powerPreference: 'high-performance' }); if (!g) throw new Error('no webgl2');
    this.cv = cv; this.cap = 48000; this.f = new Float32Array(this.cap * 9); this.u = new Uint32Array(this.f.buffer); this.ix = new Uint32Array(this.cap * 3);
    const sh = (t, s) => { const q = g.createShader(t); g.shaderSource(q, s); g.compileShader(q); if (!g.getShaderParameter(q, g.COMPILE_STATUS)) throw new Error(g.getShaderInfoLog(q)); return q; }, p = this.p = g.createProgram();
    g.attachShader(p, sh(g.VERTEX_SHADER, `#version 300 es
layout(location=0) in vec2 p;layout(location=1) in vec4 q;layout(location=2) in vec2 r;layout(location=3) in vec4 c;uniform vec2 S;out vec4 Q;out vec2 R;out vec4 C;
void main(){Q=q;R=r;C=c;gl_Position=vec4(p.x/S.x*2.-1.,1.-p.y/S.y*2.,0,1);}`));
    // Q: along, across, length, half the width. R: how far it glows, how hot its middle is. A width below 0 is a flat face
    g.attachShader(p, sh(g.FRAGMENT_SHADER, `#version 300 es
precision highp float;in vec4 Q;in vec2 R;in vec4 C;out vec4 o;uniform float px;
void main(){if(Q.w<0.){o=vec4(C.rgb*C.a,C.a*R.y);return;}
float d=length(vec2(Q.x-clamp(Q.x,0.,Q.z),Q.y)),k=clamp((Q.w-d)*px+.5,0.,1.),g=max(0.,1.-d/R.x);g=g*g*g*.42;
vec3 w=mix(C.rgb,vec3(1),clamp(R.y,0.,1.)*.75);o=vec4((w*k+C.rgb*g)*C.a,0);}`));
    g.linkProgram(p); if (!g.getProgramParameter(p, g.LINK_STATUS)) throw new Error(g.getProgramInfoLog(p)); g.useProgram(p); this.S = g.getUniformLocation(p, 'S'); this.px = g.getUniformLocation(p, 'px');
    this.vb = g.createBuffer(); this.ib = g.createBuffer(); g.bindBuffer(g.ARRAY_BUFFER, this.vb); g.bufferData(g.ARRAY_BUFFER, this.f.byteLength, g.DYNAMIC_DRAW); g.bindBuffer(g.ELEMENT_ARRAY_BUFFER, this.ib); g.bufferData(g.ELEMENT_ARRAY_BUFFER, this.ix.byteLength, g.DYNAMIC_DRAW);
    [[2, g.FLOAT, 0], [4, g.FLOAT, 8], [2, g.FLOAT, 24], [4, g.UNSIGNED_BYTE, 32]].forEach(([n, t, at], i) => { g.enableVertexAttribArray(i); g.vertexAttribPointer(i, n, t, t !== g.FLOAT, 36, at); }); g.enable(g.BLEND); g.blendFunc(g.ONE, g.ONE_MINUS_SRC_ALPHA);
  }
  size(w, h, r) { this.w = w; this.h = h; this.r = r; this.cv.width = Math.round(w * r); this.cv.height = Math.round(h * r); this.g.viewport(0, 0, this.cv.width, this.cv.height); }
  start() { this.n = 0; this.m = 0; }
  v(x, y, a, b, c, d, e, f, k) { const i = this.n * 9, F = this.f; F[i] = x; F[i + 1] = y; F[i + 2] = a; F[i + 3] = b; F[i + 4] = c; F[i + 5] = d; F[i + 6] = e; F[i + 7] = f; this.u[i + 8] = k; return this.n++; }
  // colours are [r,g,b] from 0 to 1, a line's strength may go over 1: what is over goes into its glow and its hot middle
  static k(c, a) { const s = a > 1 ? 1 : a < 0 ? 0 : a; return (c[0] * 255 | 0) | (c[1] * 255 | 0) << 8 | (c[2] * 255 | 0) << 16 | (s * 255 | 0) << 24; }
  line(x, y, X, Y, c, a = 1, w = 1.4, glow = 7, a2 = a) {
    if (this.n > this.cap - 8 || (a < .004 && a2 < .004)) return; const dx = X - x, dy = Y - y, L = Math.hypot(dx, dy), u = L > 1e-4 ? dx / L : 1, v = L > 1e-4 ? dy / L : 0, g = glow * (a > 1 ? 1 + (a - 1) * .35 : 1), e = g + 1, E = e, q = w / 2, h = a > 1 ? Math.min(.62, (a - 1) * .7 + .12) : a * .12, k = Light.k(c, a), K = a2 === a ? k : Light.k(c, a2);
    const A = this.v(x - u * e + v * E, y - v * e - u * E, -e, -E, L, q, g, h, k), B = this.v(x - u * e - v * E, y - v * e + u * E, -e, E, L, q, g, h, k), D = this.v(X + u * e + v * E, Y + v * e - u * E, L + e, -E, L, q, g, h, K), C = this.v(X + u * e - v * E, Y + v * e + u * E, L + e, E, L, q, g, h, K), I = this.ix, m = this.m;
    I[m] = A; I[m + 1] = B; I[m + 2] = C; I[m + 3] = A; I[m + 4] = C; I[m + 5] = D; this.m = m + 6;
  }
  // a piece of a ribbon: it shares its edges with the next piece (n, m: which way is across at either end), so a bend shows no seam
  piece(x, y, nx, ny, X, Y, mx, my, c, a, w, glow) {
    if (this.n > this.cap - 8 || a < .004) return; const g = glow * (a > 1 ? 1 + (a - 1) * .35 : 1), E = g + 1, q = w / 2, h = a > 1 ? Math.min(.62, (a - 1) * .7 + .12) : a * .12, k = Light.k(c, a), I = this.ix, m = this.m;
    const A = this.v(x - nx * E, y - ny * E, 0, -E, 1, q, g, h, k), B = this.v(x + nx * E, y + ny * E, 0, E, 1, q, g, h, k), D = this.v(X - mx * E, Y - my * E, 0, -E, 1, q, g, h, k), C = this.v(X + mx * E, Y + my * E, 0, E, 1, q, g, h, k); I[m] = A; I[m + 1] = B; I[m + 2] = C; I[m + 3] = A; I[m + 4] = C; I[m + 5] = D; this.m = m + 6;
  }
  dot(x, y, r, c, a = 1, core = 0) { this.line(x, y, x, y, c, a, core, r); }
  // a face: over 1 covers what is behind, over 0 only adds light
  face(pts, c, a = 1, over = 1) { if (this.n + pts.length > this.cap) return; const k = Light.k(c, a); let f = -1, l = -1; pts.forEach((p, i) => { const n = this.v(p[0], p[1], 0, 0, 0, -1, 0, over, p.k || k); if (!i) f = n; else { if (i > 1) { const m = this.m; this.ix[m] = f; this.ix[m + 1] = l; this.ix[m + 2] = n; this.m = m + 3; } l = n; } }); }
  // a soft round pool of light lying on the table
  pool(x, y, rx, ry, c, a) { const k = Light.k(c, a), z = Light.k(c, 0), o = this.v(x, y, 0, 0, 0, -1, 0, 0, k); let l = -1, f = -1; for (let i = 0; i <= 20; i++) { const t = i / 20 * Math.PI * 2, n = this.v(x + Math.cos(t) * rx, y + Math.sin(t) * ry, 0, 0, 0, -1, 0, 0, z); if (l >= 0) { const m = this.m; this.ix[m] = o; this.ix[m + 1] = l; this.ix[m + 2] = n; this.m = m + 3; } l = n; } }
  end() {
    const g = this.g; g.uniform2f(this.S, this.w, this.h); g.uniform1f(this.px, this.r); g.clearColor(.016, .012, .035, 1); g.clear(g.COLOR_BUFFER_BIT);
    g.bufferData(g.ARRAY_BUFFER, this.f.byteLength, g.DYNAMIC_DRAW); g.bufferSubData(g.ARRAY_BUFFER, 0, this.f, 0, this.n * 9); g.bufferData(g.ELEMENT_ARRAY_BUFFER, this.ix.byteLength, g.DYNAMIC_DRAW); g.bufferSubData(g.ELEMENT_ARRAY_BUFFER, 0, this.ix, 0, this.m); g.drawElements(g.TRIANGLES, this.m, g.UNSIGNED_INT, 0);
  }
}
