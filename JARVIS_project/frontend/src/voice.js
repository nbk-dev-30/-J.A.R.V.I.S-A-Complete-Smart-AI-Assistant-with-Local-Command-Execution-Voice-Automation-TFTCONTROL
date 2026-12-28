// Push to talk with end-of-speech detection, and sentence-by-sentence playback.
let recorder, watcher, player, buffer = "", spoke = false, fetching = Promise.resolve(), queue = Promise.resolve(), turn = 0;

// true = Daniel (local Kokoro, slow on a CPU). false = the browser's own voice (starts almost at once).
const USE_DANIEL = false;
let pending = null;   // the permission question waiting for an answer
let talking = false;  // true while the current exchange is by voice

// Music or video on: close the microphone completely, until you turn it on again yourself.
let mediaOn = false, restoreWake = false;
function onMedia(playing) {
  if (playing === mediaOn) return;
  mediaOn = playing;
  if (playing) return micOff();
  if (restoreWake && $("wake").getAttribute("aria-pressed") !== "true") $("wake").click();
  restoreWake = false;
}
function micOff() {
  talking = false;
  restoreWake = restoreWake || $("wake").getAttribute("aria-pressed") === "true";
  if (recorder?.state === "recording") { recorder.onstop = null; recorder.stop(); }
  stopMic();
  sleep();                          // wake word off (deck.js)
}

// After a spoken reply, listen again without needing the wake word.
function followUp() {
  const mine = turn;
  const wait = setInterval(() => {
    if (mine !== turn || mediaOn) return clearInterval(wait);
    if (reply || speechSynthesis.speaking || speechSynthesis.pending || (player && !player.paused)) return;
    clearInterval(wait);
    setTimeout(() => { if (mine === turn && !reply && recorder?.state !== "recording") $("mic").click(); }, 400);
  }, 200);
}

async function post(path, body, type) {
  const response = await fetch(path, { method: "POST", headers: { "Content-Type": type }, body });
  if (!response.ok) throw new Error((await response.json().catch(() => ({}))).error || `HTTP ${response.status}`);
  return response;
}
function hush() {
  turn++;
  spoke = false;
  buffer = "";
  player?.pause();
  speechSynthesis.cancel();
  queue = Promise.resolve();
  fetching = Promise.resolve();
}
function browserSay(text) {
  const voices = speechSynthesis.getVoices();
  const u = new SpeechSynthesisUtterance(text);
  u.voice = ["Ryan", "George", "UK English Male"].map((n) => voices.find((v) => v.name.includes(n))).find(Boolean)
    || voices.find((v) => v.lang === "en-GB") || null;
  u.rate = 1.05;
  const mine = turn;
  player = { paused: false, pause() { this.paused = true; } };   // lets the wake word know we are talking
  const handle_ = player;
  return new Promise((done) => {
    u.onstart = () => setState("speaking");
    // A background tab can lose the "end" event, which left the wake word deaf. Time out as a backstop.
    const finish = () => {
      clearTimeout(limit);
      if (!speechSynthesis.pending) handle_.paused = true;
      if (mine === turn && !reply) setState("standby");
      done();
    };
    const limit = setTimeout(() => { speechSynthesis.cancel(); finish(); }, 5000 + text.length * 110);
    u.onend = u.onerror = finish;
    speechSynthesis.resume();       // Chromium can leave the speech queue stuck
    speechSynthesis.speak(u);       // the browser queues sentences with no gap
  });
}
function say(text) {
  text = text.replace(/[*#`_]/g, "");
  if (!prefs.speak || !text.trim()) return Promise.resolve();
  if (!USE_DANIEL) return browserSay(text);
  const mine = turn;
  // Fetch straight away so the next sentence is ready when this one ends.
  const audioFile = fetching.then(() => mine === turn && post("/tts", JSON.stringify({ text }), "application/json").then((r) => r.blob())).catch((e) => e);
  fetching = audioFile;
  queue = queue.then(async () => {
    const result = await audioFile;
    if (mine !== turn) return;
    if (result instanceof Error) return addLine("System", `Voice: ${result.message}`);
    const url = URL.createObjectURL(result);
    player = new Audio(url);
    setState("speaking");
    await new Promise((done) => { player.onpause = player.onerror = done; player.play().catch(done); });
    URL.revokeObjectURL(url);
    if (mine === turn && !reply) setState("standby");
  });
  return queue;
}

const card = document.createElement("div");
card.style.cssText = "position:fixed;left:50%;bottom:24px;transform:translateX(-50%);z-index:99;max-width:90vw;" +
  "padding:16px;border:1px solid #4cf;border-radius:10px;background:#061018;color:#def;overflow-wrap:anywhere";
const question = document.createElement("p"), yes = document.createElement("button"), no = document.createElement("button");
yes.textContent = "ALLOW";
no.textContent = "DENY";
yes.className = no.className = "chip";
card.append(question, yes, no);

// Permission by voice. Uses its own audio and recorder, so nothing else can cancel it.
const pause = (ms) => new Promise((r) => setTimeout(r, ms));
async function speakQuestion() {
  const text = "I need your permission, sir. Allow, or deny?";     // short, so it is not seen as media
  speechSynthesis.cancel();
  try {
    const clip = await (await post("/tts", JSON.stringify({ text }), "application/json")).blob();
    const sound = new Audio(URL.createObjectURL(clip));
    await Promise.race([new Promise((done) => { sound.onended = sound.onerror = done; sound.play().catch(done); }), pause(7000)]);
  } catch {
    speechSynthesis.speak(new SpeechSynthesisUtterance(text));
    await pause(3500);
  }
}
async function hearAnswer(id) {
  const mic = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: true, noiseSuppression: true } });
  try {
    for (let go = 0; go < 4 && pending === id; go++) {
      const chunks = [], rec = new MediaRecorder(mic);
      rec.ondataavailable = (e) => chunks.push(e.data);
      const stopped = new Promise((done) => { rec.onstop = done; });
      setState("listening");
      rec.start();
      await pause(3000);
      rec.stop();
      await stopped;
      if (pending !== id) return;
      const wav = await toWav(new Blob(chunks, { type: rec.mimeType }));
      const { text = "" } = await (await post("/stt", wav, "audio/wav")).json();
      if (pending !== id) return;
      if (text) $("sttText").textContent = text;
      if (/\b(no|nope|don't|do not|deny|denied|cancel|stop)\b/i.test(text)) return decide(false);
      if (/\b(yes|yeah|yep|sure|okay|ok|allow|allowed|aloud|a low|go ahead|do it)\b/i.test(text)) return decide(true);
    }
  } finally {
    mic.getTracks().forEach((t) => t.stop());
  }
}

function closeCard() {
  pending = null;
  card.remove();
}
function decide(ok) {
  if (!pending) return;
  send({ type: "permission", id: pending, ok });
  closeCard();
  hush();                                   // stop the question and any recording of the answer
  if (recorder?.state === "recording") recorder.stop();
  setState("thinking");
}
yes.onclick = () => decide(true);
no.onclick = () => decide(false);

const baseHandle = handle;
window.handle = (event) => {
  if (event.type === "media") return onMedia(event.playing);
  if (event.type === "confirm") {
    pending = event.id;
    question.textContent = event.text;
    document.body.append(card);
    buffer = "";
    const id = event.id;
    if (recorder?.state === "recording") { recorder.onstop = null; recorder.stop(); clearInterval(watcher); }
    stopMic();
    speakQuestion().then(() => pending === id && hearAnswer(id))
      .catch((e) => addLine("System", `Permission by voice: ${e.message}. Use the buttons.`));
    return;
  }
  if (["confirm_end", "done", "error"].includes(event.type)) closeCard();
  const active = reply;
  baseHandle(event);
  if (!active) return;
  if (event.type === "delta") {
    buffer += event.text;
    // Short first piece so speech starts early; medium pieces after it to avoid gaps.
    const pattern = !USE_DANIEL ? /^[\s\S]*?[.!?]\s+/
      : spoke ? /^[\s\S]{60,}?[.!?]\s+|^[\s\S]{140,}?[,;:]\s+/ : /^[\s\S]*?[.!?]\s+|^[\s\S]{20,}?[,;:]\s+/;
    const match = buffer.match(pattern);
    if (match) { say(match[0]); spoke = true; buffer = buffer.slice(match[0].length); }
  } else if (event.type === "done") {
    say(buffer); buffer = ""; spoke = false;
    if (talking) followUp();
  }
};

const startMeter = $("mic").onclick;
$("mic").onclick = async () => {
  if (recorder?.state === "recording") return recorder.stop();
  if (reply && !pending) $("stop").click();
  hush();
  await startMeter();
  if (!stream) return;
  const chunks = [], began = Date.now(), mine = turn;
  let heard = 0;
  recorder = new MediaRecorder(stream);
  recorder.ondataavailable = (e) => chunks.push(e.data);
  recorder.onstop = async () => {
    clearInterval(watcher);
    stopMic();
    if (mine !== turn || !heard) return setState("standby");
    setState("thinking");
    try {
      const { text } = await (await post("/stt", await toWav(new Blob(chunks, { type: recorder.mimeType })), "audio/wav")).json();
      if (mine !== turn) return;
      if (!text) return setState("standby");
      if (pending) {
        if (/\b(no|nope|don't|do not|deny|cancel|stop)\b/i.test(text)) return decide(false);
        if (/\b(yes|yeah|yep|sure|okay|ok|allow|allowed|go ahead|do it)\b/i.test(text)) return decide(true);
        return setState("standby");                 // unclear: use the buttons
      }
      if (/^\W*(thanks?( you)?|bye|goodbye|stop|that'?s all|you)( jarvis)?\W*$/i.test(text)) {
        talking = false;                              // end of the conversation
        return setState("standby");
      }
      talking = true;
      $("text").value = $("sttText").textContent = text;
      $("say").requestSubmit();
    } catch (e) { setState("error"); addLine("System", `Speech: ${e.message}`); }
  };
  recorder.start();
  $("mic").setAttribute("aria-label", "Send now");
  watcher = setInterval(() => {
    if (Viz.level?.() > 0.12) heard = Date.now();
    const quiet = heard ? Date.now() - heard > 650 : Date.now() - began > 8000;
    if (quiet || Date.now() - began > 30000 || !stream) recorder.stop();
  }, 100);
};
$("stop").addEventListener("click", () => { talking = false; closeCard(); hush(); if (recorder?.state === "recording") recorder.stop(); });
$("say").addEventListener("submit", (e) => {
  if (e.submitter) talking = false;
  hush();
});

// Send recordings as 16 kHz 16-bit WAV.
async function toWav(blob) {
  const context = new AudioContext({ sampleRate: 16000 });
  const audio = await context.decodeAudioData(await blob.arrayBuffer());
  await context.close();
  const samples = audio.getChannelData(0);
  const view = new DataView(new ArrayBuffer(44 + samples.length * 2));
  const tag = (at, s) => [...s].forEach((c, i) => view.setUint8(at + i, c.charCodeAt(0)));
  tag(0, "RIFF"); view.setUint32(4, 36 + samples.length * 2, true); tag(8, "WAVE");
  tag(12, "fmt "); view.setUint32(16, 16, true); view.setUint16(20, 1, true); view.setUint16(22, 1, true);
  view.setUint32(24, audio.sampleRate, true); view.setUint32(28, audio.sampleRate * 2, true);
  view.setUint16(32, 2, true); view.setUint16(34, 16, true);
  tag(36, "data"); view.setUint32(40, samples.length * 2, true);
  samples.forEach((s, i) => view.setInt16(44 + i * 2, Math.max(-1, Math.min(1, s)) * 32767, true));
  return new Blob([view], { type: "audio/wav" });
}

