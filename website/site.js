"use strict";
const still = matchMedia("(prefers-reduced-motion: reduce)");

// Pictures and text arrive when they are scrolled to.
const watcher = new IntersectionObserver((entries) => {
  for (const e of entries) if (e.isIntersecting) { e.target.classList.add("here"); watcher.unobserve(e.target); }
}, { threshold: 0.18 });
document.querySelectorAll(".fade, .from-left, .from-right, .grow").forEach((el) => watcher.observe(el));

// The bar at the top stays on screen, and turns white once the page has moved under it.
const bar = document.getElementById("bar");
const moved = () => bar.classList.toggle("moved", scrollY > 10);
addEventListener("scroll", moved, { passive: true });
moved();

// The pitch demonstration: pictures and numbers from the app (the Tapered wing preset at 20 m/s).
const lift = [5.62, 14.46, 23.27, 32.18, 40.56, 48.50, 54.58, 60.58, 65.65, 68.87, 69.84];
const drag = [0.619, 0.774, 1.10, 1.59, 2.21, 2.97, 3.85, 4.79, 5.79, 6.79, 7.73];
const slider = document.getElementById("slider");
const frames = lift.map((_, i) => `images/pitch-${String(2 * i).padStart(2, "0")}.webp`);
const load = () => frames.forEach((src) => { new Image().src = src; });
if (document.readyState === "complete") load(); else addEventListener("load", load);
function showPitch() {
  const i = slider.value / 2;
  document.getElementById("frame").src = frames[i];
  document.getElementById("pitch").textContent = `${slider.value}°`;
  document.getElementById("lift").textContent = `${lift[i].toFixed(1)} N`;
  document.getElementById("drag").textContent = `${drag[i].toFixed(2)} N`;
}
slider.addEventListener("input", showPitch);
showPitch();

// ---- The flying wing in rough air: the app's own home screen (drawWing in
// src/ui/Home.cpp), with the same shape, light, gusts and wind.
const smooth = (a, b, x) => { const t = Math.min(Math.max((x - a) / (b - a), 0), 1); return t * t * (3 - 2 * t); };
function hash2(x, y) {
  let h = (Math.imul(x, 374761393) + Math.imul(y, 668265263)) >>> 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177) >>> 0;
  return ((h ^ (h >>> 16)) & 0xffff) / 65535;
}
function noise(x, y) {
  const ix = Math.floor(x), iy = Math.floor(y);
  let tx = x - ix, ty = y - iy;
  tx = tx * tx * (3 - 2 * tx); ty = ty * ty * (3 - 2 * ty);
  const a = hash2(ix, iy), b = hash2(ix + 1, iy), c = hash2(ix, iy + 1), d = hash2(ix + 1, iy + 1);
  return a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty;
}
const wander = (t, rate, seed) => 2 * noise(t * rate, seed * 17.3 + 0.5) - 1;

// Column-major 4x4 matrices.
const mul = (a, b) => { const o = new Float32Array(16); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) for (let k = 0; k < 4; k++) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k]; return o; };
const turn = (axis, deg) => {
  const c = Math.cos(deg * Math.PI / 180), s = Math.sin(deg * Math.PI / 180);
  return axis === "x" ? [1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1] : axis === "y" ? [c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1] : [c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
};
const unit = (v) => { const l = Math.hypot(...v); return v.map((x) => x / l); };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const eye = [-1.5, -0.45, 2.35], light = unit([-0.35, -0.3, 1]);
const camera = (() => {
  const f = unit(eye.map((x) => -x)), s = unit(cross(f, [0, 0, 1])), u = cross(s, f);
  const look = [s[0], u[0], -f[0], 0, s[1], u[1], -f[1], 0, s[2], u[2], -f[2], 0, -dot(s, eye), -dot(u, eye), dot(f, eye), 1];
  const k = 1 / Math.tan(35 * Math.PI / 360), n = 0.05, r = 20;
  return mul([k, 0, 0, 0, 0, k, 0, 0, 0, 0, (r + n) / (n - r), -1, 0, 0, 2 * r * n / (n - r), 0], look);
})();

const VERTEX = `attribute vec3 aPosition, aNormal; uniform mat4 uMvp, uModel; varying vec3 vPos, vNormal;
void main() { vPos = vec3(uModel * vec4(aPosition, 1.0)); vNormal = mat3(uModel) * aNormal; gl_Position = uMvp * vec4(aPosition, 1.0); }`;
const FRAGMENT = `precision highp float; varying vec3 vPos, vNormal; uniform vec3 uLight, uEye;
void main() {
  vec3 n = normalize(vNormal), v = normalize(uEye - vPos);
  if (dot(n, v) < 0.0) n = -n;
  float diffuse = max(dot(n, uLight), 0.0), sky = 0.5 + 0.5 * n.z, spec = pow(max(dot(n, normalize(uLight + v)), 0.0), 40.0);
  gl_FragColor = vec4(vec3(0.16, 0.18, 0.22) + vec3(0.22, 0.23, 0.25) * diffuse + vec3(0.10, 0.11, 0.14) * sky + 0.35 * spec, 1.0);
}`;

async function fly() {
  const hero = document.getElementById("hero"), behind = document.getElementById("behind"), front = document.getElementById("front"), canvas = document.getElementById("wing");
  const gl = canvas.getContext("webgl", { antialias: true, alpha: true });
  if (!gl) return;
  const file = await (await fetch("images/wing.bin")).arrayBuffer();
  const [corners, count] = new Uint32Array(file, 0, 2);
  const program = gl.createProgram();
  for (const [type, source] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, FRAGMENT]]) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, source); gl.compileShader(shader); gl.attachShader(program, shader);
  }
  gl.linkProgram(program); gl.useProgram(program);
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(file, 8, corners * 6), gl.STATIC_DRAW);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer());
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(file, 8 + corners * 24, count), gl.STATIC_DRAW);
  ["aPosition", "aNormal"].forEach((name, i) => {
    const at = gl.getAttribLocation(program, name);
    gl.enableVertexAttribArray(at); gl.vertexAttribPointer(at, 3, gl.FLOAT, false, 24, i * 12);
  });
  const where = (name) => gl.getUniformLocation(program, name);
  gl.uniform3fv(where("uLight"), light); gl.uniform3fv(where("uEye"), eye);
  const uMvp = where("uMvp"), uModel = where("uModel");
  gl.enable(gl.DEPTH_TEST);

  let w = 0, h = 0, scale = 0, cx = 0, cy = 0;
  const under = behind.getContext("2d"), over = front.getContext("2d");
  function fit() {
    const dpr = Math.min(devicePixelRatio || 1, 2);
    w = hero.clientWidth; h = hero.clientHeight;
    scale = 0.29 * Math.min(Math.max(w, 1.1 * Math.min(h, 560)), 1.6 * h); cx = 0.5 * w; cy = 0.57 * h;
    for (const c of [behind, front]) { c.width = w * dpr; c.height = h * dpr; c.style.width = w + "px"; c.style.height = h + "px"; c.getContext("2d").setTransform(dpr, 0, 0, dpr, 0, 0); }
    canvas.width = canvas.height = Math.round(2 * scale * dpr);
    canvas.style.width = canvas.style.height = 2 * scale + "px";
    canvas.style.left = cx - scale + "px"; canvas.style.top = cy - scale + "px";
    gl.viewport(0, 0, canvas.width, canvas.height);
  }

  const HEADING = -40, ch = Math.cos(HEADING * Math.PI / 180), sh = Math.sin(HEADING * Math.PI / 180);
  const FROM = -1.25, TO = 1.45, STREAKS = 130, POINTS = 14;
  let travelled = 3, last = 0;
  function draw(now) {
    const t = now + 40;
    const step = Math.min(Math.max(now - last, 0), 0.05);
    last = now;
    const bank = 11 * wander(t, 0.30, 1) + 3.5 * wander(t, 1.1, 2) + 0.7 * wander(t, 4, 3);
    const pitch = -4 + 3.5 * wander(t, 0.35, 4) + 1.3 * wander(t, 1.5, 5) + 0.3 * wander(t, 4.5, 6);
    const heave = 0.050 * wander(t, 0.40, 7) + 0.012 * wander(t, 1.6, 8);
    const heading = HEADING + 8 * wander(t, 0.16, 9) + 1.2 * wander(t, 1.2, 10);
    travelled += step * (0.85 + 0.30 * wander(t, 0.5, 11));
    const model = mul(mul(mul([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, heave, 1], turn("z", heading)), turn("x", bank)), turn("y", pitch));
    gl.clearColor(0, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.uniformMatrix4fv(uModel, false, model);
    gl.uniformMatrix4fv(uMvp, false, mul(camera, model));
    gl.drawElements(gl.TRIANGLES, count, gl.UNSIGNED_SHORT, 0);

    const place = (x, y, z, seed) => {
      const near = Math.exp(-(x * x) / 0.075) * smooth(0.62, 0.40, Math.abs(y));
      z += (z >= 0 ? 0.085 : -0.085) * near * Math.exp(-Math.abs(z) / 0.12);
      if (x > 0.05) for (const side of [-1, 1]) {  // rolling up behind each tip
        const dy = y - side * 0.49, a = side * 7 * (x - 0.05) * Math.exp(-(dy * dy + z * z) / 0.016), c = Math.cos(a), s = Math.sin(a);
        y = side * 0.49 + dy * c - z * s; z = dy * s + z * c;
      }
      z += 0.020 * wander(x - travelled, 2.6, seed) + 0.6 * heave;
      y += 0.012 * wander(x - travelled, 2.1, seed + 50);
      const X = ch * x - sh * y, Y = sh * x + ch * y, m = camera;
      const q = m[3] * X + m[7] * Y + m[11] * z + m[15];
      return [cx + (m[0] * X + m[4] * Y + m[8] * z + m[12]) / q * scale, cy - (m[1] * X + m[5] * Y + m[9] * z + m[13]) / q * scale];
    };
    under.clearRect(0, 0, w, h); over.clearRect(0, 0, w, h);
    for (let i = 0; i < STREAKS; i++) {
      const tip = i % 3 === 0;
      const y = tip ? (i % 2 === 0 ? 1 : -1) * (0.42 + 0.14 * hash2(i, 3)) : -0.85 + 1.7 * hash2(i, 1);
      const z = tip ? -0.07 + 0.14 * hash2(i, 2) : -0.26 + 0.52 * hash2(i, 2);
      const g = z >= 0 ? over : under;
      const length = 0.16 + 0.20 * hash2(i, 4), way = TO - FROM + length;
      const head = FROM + (travelled * (0.85 + 0.3 * hash2(i, 5)) + hash2(i, 6) * way) % way;
      let from = place(head, y, z, i);
      for (let k = 1; k < POINTS; k++) {
        const f = k / (POINTS - 1), x = head - f * length, to = place(x, y, z, i);
        const ends = smooth(FROM, FROM + 0.35, x) * smooth(TO, TO - 0.45, x);
        const clear = smooth(cy - 0.72 * scale, cy - 0.45 * scale, to[1]);  // not across the title
        g.strokeStyle = `rgba(255,255,255,${(0.5 * (1 - f) * ends * clear).toFixed(3)})`;
        g.lineWidth = 1.7 - 0.9 * f;
        g.beginPath(); g.moveTo(from[0], from[1]); g.lineTo(to[0], to[1]); g.stroke();
        from = to;
      }
    }
  }

  let seen = true, running = false;
  const loop = (ms) => {
    if (!seen || document.hidden || still.matches) { running = false; return; }
    draw(ms / 1000);
    requestAnimationFrame(loop);
  };
  const go = () => { if (!running && seen && !still.matches) { running = true; requestAnimationFrame(loop); } };
  new IntersectionObserver((e) => { seen = e[0].isIntersecting; go(); }).observe(hero);
  document.addEventListener("visibilitychange", go);
  still.addEventListener("change", go);
  addEventListener("resize", () => { fit(); if (!running) draw(last); });
  fit(); draw(0); go();
}
fly();
