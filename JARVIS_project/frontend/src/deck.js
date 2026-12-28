// Mode deck, boot sweep and the local wake-word switch.
all("#preview button").forEach((b, i) => { b.className = "chip"; b.dataset.s = Viz.states[i]; });
const baseState = setState;
window.setState = (state) => {
  baseState(state);
  all("#preview button").forEach((b) => b.setAttribute("aria-pressed", b.dataset.s === state));
};
setState("standby");

let ear, earAudio, earStream;
function sleep() {
  ear?.close();
  earAudio?.close();
  earStream?.getTracks().forEach((t) => t.stop());
  ear = earAudio = earStream = null;
  $("wake").textContent = "WAKE WORD: OFF";
  $("wake").setAttribute("aria-pressed", "false");
}
function beep() {
  const tone = earAudio.createOscillator(), gain = earAudio.createGain();
  gain.gain.value = 0.1;
  tone.frequency.value = 880;
  tone.connect(gain).connect(earAudio.destination);
  tone.start();
  tone.stop(earAudio.currentTime + 0.12);
}
const busy = () => reply || recorder?.state === "recording" || (player && !player.paused);
$("wake").onclick = async () => {
  if (earAudio) return sleep();
  try {
    earAudio = new AudioContext({ sampleRate: 16000 });
    earStream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: true, noiseSuppression: true } });
    ear = new WebSocket(`ws://${location.host}/wake`);
    ear.onclose = () => { sleep(); toast("Wake word stopped. Check the terminal."); };
    ear.onmessage = () => { if (!busy()) { beep(); setTimeout(() => $("mic").click(), 200); } };
    const tap = earAudio.createScriptProcessor(2048, 1, 1);
    tap.onaudioprocess = ({ inputBuffer }) => {
      // Skip while busy, so JARVIS does not wake itself.
      if (ear?.readyState !== WebSocket.OPEN || busy()) return;
      ear.send(Int16Array.from(inputBuffer.getChannelData(0), (s) => Math.max(-1, Math.min(1, s)) * 32767));
    };
    earAudio.createMediaStreamSource(earStream).connect(tap);
    tap.connect(earAudio.destination);
    $("wake").textContent = "SAY “HEY JARVIS”";
    $("wake").setAttribute("aria-pressed", "true");
  } catch {
    sleep();
    toast("Microphone unavailable");
  }
};
// Closing on purpose must not raise the warning.
const quietSleep = sleep;
sleep = () => { if (ear) ear.onclose = null; quietSleep(); };

// Original layout: voice switch, new chat, status line and timing.
const showVoice = () => ($("voice").textContent = `VOICE: ${prefs.speak ? "ON" : "OFF"}`);
$("voice").onclick = () => { document.querySelector('[data-pref="speak"]').click(); if (!prefs.speak) hush(); };
document.querySelector('[data-pref="speak"]').addEventListener("change", showVoice);
showVoice();
$("clear").onclick = () => { $("stop").click(); $("log").replaceChildren(); $("sttText").textContent = "—"; socket.close(); };
const baseStatus = window.onStatus;
window.onStatus = (status, ms) => {
  baseStatus(status, ms);
  for (const [id, label, key] of [["backend", "STT", "Speech to text"], ["brain", "AI", "AI"]]) {
    $(id).textContent = `${label}: ${status.configured[key] ? "CONFIGURED" : "NOT CONFIGURED"}`;
    $(id).className = status.configured[key] ? "" : "off";
  }
};
let asked = 0;
$("say").addEventListener("submit", () => { asked = performance.now(); $("sttStatus").textContent = "Waiting for AI"; });
const voiceHandle = window.handle;
window.handle = (event) => {
  if (event.type === "delta" && asked) { $("sttTiming").textContent = `first word ${((performance.now() - asked) / 1000).toFixed(1)} s`; asked = 0; }
  if (event.type === "done" || event.type === "error") $("sttStatus").textContent = "Ready";
  voiceHandle(event);
};

// Remember whether you want the wake word on, and keep it that way except while media plays.
const wanted = () => { try { return localStorage.getItem("wake") === "on"; } catch { return false; } };
$("wake").addEventListener("click", (e) => {
  if (e.isTrusted) try { localStorage.setItem("wake", earAudio ? "on" : "off"); } catch {}
});
setInterval(() => {
  if (!wanted() || mediaOn) return;
  if (!earAudio) $("wake").click();                            // switched off by media or an error
  else if (earAudio.state === "suspended") earAudio.resume();  // paused by the browser
}, 3000);
toast("Dashboard version 10 loaded");
