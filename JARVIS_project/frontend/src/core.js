// The original JARVIS core animation.
const Viz = (() => {
  const canvas = document.querySelector('#core'), ctx = canvas.getContext('2d'), box = canvas.parentElement;
  const cfg = (speed, glow) => ({ speed, glow });
  const STATES = { idle: cfg(1, .7), listening: cfg(1.4, .9), processing: cfg(5.5, 1), speaking: cfg(1.6, 1),
    executing: cfg(3, 1), error: cfg(.4, .9), warning: cfg(.7, .9), offline: cfg(.2, .3) };
  const names = { standby: 'idle', thinking: 'processing' };
  let state = 'idle', kick = 0, micLevel = 0;
  const api = { level: null, states: ['standby','listening','thinking','speaking','executing','error','warning','offline'],
    set: (s) => { state = names[s] ?? s; } };
  /* ---------- canvas core ---------- */
  const TAU = Math.PI * 2;
  const C  = (a) => `rgba(0,229,255,${a})`;
  const B  = (a) => `rgba(30,120,255,${a})`;
  const Wt = (a) => `rgba(215,252,255,${a})`;

  let W = 0, H = 0, dpr = 1, cx = 0, cy = 0, R = 0;
  function resize() {
    const s = Math.max(120, Math.floor(Math.min(box.clientWidth, box.clientHeight)));
    dpr = Math.min(window.devicePixelRatio || 1, 2);
    canvas.style.width = canvas.style.height = s + 'px';
    canvas.width = canvas.height = Math.round(s * dpr);
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    W = H = s; cx = cy = s / 2; R = s / 2 * 0.96;
  }
  new ResizeObserver(resize).observe(box);
  window.addEventListener('resize', resize);
  resize();

  let t = 0, last = performance.now(), speed = 1, glow = 0.7, amp = 0, waveAcc = 0.55;
  let waves = [];
  const mix = { listening: 0, processing: 0, speaking: 0 };
  const ang = { tick: 0, dash: 0, thick: 0, node: 0, fine: 0, dot: 0, scan: 0, core: 0 };

  function ring(r, a0, a1, w, style) {
    ctx.beginPath(); ctx.arc(cx, cy, r, a0, a1);
    ctx.lineWidth = w; ctx.strokeStyle = style; ctx.stroke();
  }
  function ticks(n, rot, r1, r2, longEvery, longR1, style, w) {
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
      const a = rot + i * TAU / n;
      const r0 = (longEvery && i % longEvery === 0) ? longR1 : r1;
      ctx.moveTo(cx + Math.cos(a) * r0, cy + Math.sin(a) * r0);
      ctx.lineTo(cx + Math.cos(a) * r2, cy + Math.sin(a) * r2);
    }
    ctx.lineWidth = w; ctx.strokeStyle = style; ctx.stroke();
  }

  function draw() {
    ctx.clearRect(0, 0, W, H);
    ctx.save();
    ctx.globalCompositeOperation = 'lighter';
    ctx.shadowColor = 'rgba(0,229,255,.9)';
    const sb = (n) => { ctx.shadowBlur = n * glow * dpr; };
    const g = glow;

    // ambient halo
    sb(0);
    const halo = ctx.createRadialGradient(cx, cy, R * 0.1, cx, cy, R);
    halo.addColorStop(0, `rgba(0,160,255,${0.22 * g})`);
    halo.addColorStop(0.55, `rgba(0,90,200,${0.10 * g})`);
    halo.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = halo; ctx.beginPath(); ctx.arc(cx, cy, R, 0, TAU); ctx.fill();

    // outer tick ring
    sb(8);
    ticks(120, ang.tick, R * 0.935, R * 0.975, 10, R * 0.90, C(0.6), 1.2);
    ring(R * 0.99, 0, TAU, 1, C(0.25));

    // ring A: dashed arcs (counter-clockwise)
    sb(10);
    [[0, .9], [1.1, 1.7], [2.1, 3.4], [3.7, 4.2], [4.6, 5.9]].forEach(([s0, s1]) =>
      ring(R * 0.86, ang.dash + s0, ang.dash + s1, 2.5, C(0.8)));
    ring(R * 0.89, 0, TAU, 1, C(0.18));

    // ring B: thin circle with nodes
    sb(8);
    ring(R * 0.76, 0, TAU, 1, C(0.35));
    for (let i = 0; i < 4; i++) {
      const a = ang.node + i * TAU / 4;
      ctx.beginPath(); ctx.arc(cx + Math.cos(a) * R * 0.76, cy + Math.sin(a) * R * 0.76, 4, 0, TAU);
      ctx.fillStyle = Wt(0.9); ctx.fill();
      ring(R * 0.76, a + 0.12, a + 0.42, 3, C(0.9));
    }

    // ring C: thick blue arcs with cyan edge
    sb(14);
    for (let i = 0; i < 3; i++) {
      const a0 = ang.thick + i * TAU / 3, a1 = a0 + TAU / 3 - 0.55;
      ring(R * 0.66, a0, a1, 9, B(0.7));
      ring(R * 0.66, a0, a1, 2, C(0.95));
    }

    // ring D: fine ticks
    sb(6);
    ticks(90, ang.fine, R * 0.52, R * 0.55, 5, R * 0.50, C(0.55), 1.1);

    // processing scanner sweep
    if (mix.processing > 0.01) {
      sb(12);
      for (let k = 0; k < 30; k++) {
        const a1 = ang.scan - k * 0.05;
        ring(R * 0.60, a1 - 0.05, a1, 7, `rgba(120,240,255,${mix.processing * (1 - k / 30) * 0.9})`);
      }
    }

    // ring E: dashed circle
    sb(8);
    ctx.setLineDash([3, 7]); ctx.lineDashOffset = ang.dot * 40;
    ring(R * 0.46, 0, TAU, 2, C(0.7));
    ctx.setLineDash([]); ctx.lineDashOffset = 0;

    // listening waves
    sb(10);
    for (const b of waves) {
      const p = (t - b) / 2.6;
      const rr = R * 0.33 + p * R * 0.63;
      ring(rr, 0, TAU, 0.6 + 2.4 * (1 - p), `rgba(0,255,200,${Math.pow(1 - p, 1.6) * 0.8})`);
    }

    // audio-reactive spokes (speaking)
    const rc = R * 0.30 * (1 + 0.14 * amp);
    if (mix.speaking > 0.01) {
      sb(10);
      const n = 96;
      ctx.beginPath();
      for (let i = 0; i < n; i++) {
        const a = i * TAU / n + ang.dot * 0.2;
        const nz = 0.5 + 0.25 * Math.sin(i * 0.9 + t * 11) + 0.25 * Math.sin(i * 2.3 - t * 7);
        const len = R * (0.012 + 0.12 * amp * nz) * mix.speaking;
        const r1 = rc * 1.18;
        ctx.moveTo(cx + Math.cos(a) * r1, cy + Math.sin(a) * r1);
        ctx.lineTo(cx + Math.cos(a) * (r1 + len), cy + Math.sin(a) * (r1 + len));
      }
      ctx.lineWidth = 2.2; ctx.strokeStyle = C(0.9 * mix.speaking); ctx.stroke();
    }

    // core
    const breathe = 1 + 0.025 * Math.sin(t * 1.6);
    const r0 = rc * breathe * (1 + 0.03 * mix.processing * Math.sin(t * 18));
    const bright = 0.75 + 0.25 * g;
    sb(0);
    const cg = ctx.createRadialGradient(cx, cy, 0, cx, cy, r0 * 1.7);
    cg.addColorStop(0, `rgba(235,255,255,${0.95 * bright})`);
    cg.addColorStop(0.22, `rgba(130,240,255,${0.9 * bright})`);
    cg.addColorStop(0.55, `rgba(0,170,255,${0.5 * bright})`);
    cg.addColorStop(1, 'rgba(0,60,160,0)');
    ctx.fillStyle = cg; ctx.beginPath(); ctx.arc(cx, cy, r0 * 1.7, 0, TAU); ctx.fill();

    sb(22);
    ring(r0, 0, TAU, 2.2, C(0.95));
    sb(10);
    ring(r0 * 0.74, 0, TAU, 1, C(0.6));
    for (let i = 0; i < 3; i++) {
      const a0 = ang.core + i * TAU / 3;
      ring(r0 * 0.58, a0, a0 + 1.4, 2.5, Wt(0.85));
    }
    // inner hexagon
    ctx.beginPath();
    for (let i = 0; i <= 6; i++) {
      const a = -ang.thick * 1.5 + i * TAU / 6;
      const x = cx + Math.cos(a) * r0 * 0.4, y = cy + Math.sin(a) * r0 * 0.4;
      i ? ctx.lineTo(x, y) : ctx.moveTo(x, y);
    }
    ctx.lineWidth = 1.5; ctx.strokeStyle = Wt(0.7); ctx.stroke();

    ctx.restore();
  }

  function frame(now) {
    const dt = Math.min(0.05, (now - last) / 1000);
    last = now; t += dt;

    micLevel = api.level ? api.level() : 0;
    const cfg = STATES[state], k = Math.min(1, dt * 3);
    speed += (cfg.speed - speed) * k;
    glow  += (cfg.glow  - glow)  * k;
    for (const s in mix) mix[s] += ((state === s ? 1 : 0) - mix[s]) * Math.min(1, dt * 4);

    ang.tick += dt * 0.12 * speed;
    ang.dash -= dt * 0.30 * speed;
    ang.thick += dt * 0.45 * speed;
    ang.node -= dt * 0.60 * speed;
    ang.fine += dt * 0.20 * speed;
    ang.dot  -= dt * 0.25 * speed;
    ang.core += dt * 0.90 * speed;
    ang.scan += dt * 3.2;

    // simulated speech envelope (syllable-like), nudged by real boundary events
    let target = 0;
    if (state === 'speaking') {
      const syl = 0.5 + 0.5 * Math.sin(t * 7.3) * Math.sin(t * 2.1 + 1);
      target = Math.min(1, 0.25 + 0.6 * syl * (0.6 + 0.4 * Math.sin(t * 13.7)) + kick * 0.3);
    }
    else if (state === 'listening') target = Math.min(0.8, micLevel * 0.9);
    kick *= Math.pow(0.02, dt);
    amp += (target - amp) * Math.min(1, dt * 12);

    // wave spawning
    if (state === 'listening') {
      waveAcc += dt;
      if (waveAcc > 0.55) { waveAcc = 0; waves.push(t); }
    } else waveAcc = 0.55;
    waves = waves.filter(b => t - b < 2.6);

    draw();
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);

  return api;
})();
