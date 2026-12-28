const $ = (id) => document.getElementById(id);

let socket, reply, sentAt, profiles = {};
const ping = () => { sentAt = performance.now(); socket.send("ping"); };
function connect() {
  socket = new WebSocket(`ws://${location.host}/ws`);
  let timer;
  socket.onopen = () => {
    $("link").textContent = "Core online";
    ping();
    setState("standby");
    send({ type: "personalities" });
    timer = setInterval(ping, 2000);
  };
  socket.onmessage = ({ data }) => {
    const status = JSON.parse(data);
    if (status.type !== "status") return handle(status);
    window.onStatus?.(status, performance.now() - sentAt);
    $("uptime").textContent = `Uptime ${status.uptime} s`;
    $("services").replaceChildren(...Object.entries(status.configured).map(([name, ok]) => {
      const li = document.createElement("li");
      const value = document.createElement("span");
      value.textContent = ok ? "Configured" : "Not configured";
      value.className = ok ? "" : "missing";
      li.append(name, value);
      return li;
    }));
  };
  socket.onclose = () => {
    clearInterval(timer);
    reply = null;
    setState("offline");
    $("link").textContent = "Core offline. Retrying";
    $("uptime").textContent = "";
    $("services").replaceChildren();
    setTimeout(connect, 3000);
  };
}
connect();

const title = (s) => s[0].toUpperCase() + s.slice(1);
function setState(state) {
  Viz.set(state);
  document.body.dataset.state = { standby: "idle", thinking: "processing" }[state] ?? state;
  $("stateLabel").textContent = $("sttState").textContent = { standby: "Idle", thinking: "Processing" }[state] ?? title(state);
}
for (const state of Viz.states) {
  const button = document.createElement("button");
  button.textContent = title(state);
  button.onclick = () => { stopMic(); setState(state); };
  $("preview").append(button);
}

// Microphone audio is only measured here, never recorded or sent.
let stream, audio, starting = false;
function stopMic() {
  stream?.getTracks().forEach((track) => track.stop());
  audio?.close();
  stream = audio = Viz.level = null;
  $("mic").setAttribute("aria-label", "Start listening");
  $("mic").setAttribute("aria-pressed", "false");
}
$("mic").onclick = async () => {
  if (starting) return;
  if (stream) { stopMic(); setState("standby"); return; }
  starting = true;
  try {
    stream = await navigator.mediaDevices.getUserMedia({ audio: true });
    audio = new AudioContext();
    const analyser = audio.createAnalyser();
    audio.createMediaStreamSource(stream).connect(analyser);
    const data = new Uint8Array(analyser.fftSize);
    Viz.level = () => {
      analyser.getByteTimeDomainData(data);
      return Math.min(1, Math.max(...data.map((v) => Math.abs(v - 128))) / 64);
    };
    $("mic").setAttribute("aria-label", "Stop listening");
    $("mic").setAttribute("aria-pressed", "true");
    setState("listening");
  } catch {
    stopMic();
    setState("error");
    addLine("System", "Microphone unavailable. Allow access in the browser and try again.");
  } finally {
    starting = false;
  }
};

function addLine(who, message) {
  const box = document.createElement("div"), text = document.createElement("p");
  box.className = `msg ${who === "You" ? "user" : who === "JARVIS" ? "jarvis" : "sys"}`;
  text.textContent = who === "You" || who === "JARVIS" ? message : `${who}: ${message}`;
  box.append(text);
  $("log").append(box);
  box.scrollIntoView({ block: "nearest" });
  return text;
}
const send = (data) => socket.readyState === WebSocket.OPEN && socket.send(JSON.stringify(data));

function showFields() {
  $("fields").replaceChildren(...Object.entries(profiles[$("persona").value]).map(([key, value]) => {
    const label = document.createElement("label");
    const input = document.createElement("input");
    input.name = key;
    input.value = value;
    label.append(key.replaceAll("_", " "), input);
    return label;
  }));
}
function handle(event) {
  if (event.type === "personalities") {
    profiles = event.all;
    $("persona").replaceChildren(...Object.keys(profiles).map((name) => new Option(name, name)));
    $("persona").value = event.active;
    showFields();
  } else if (event.type === "delta") {
    if (!reply) return;
    setState("speaking");
    reply.textContent += event.text;
    reply.scrollIntoView({ block: "nearest" });
  } else if (event.type === "tool") {
    setState("executing");
    addLine("Tool", event.name);
  } else if (event.type === "done") {
    window.onActivity?.("JARVIS", reply?.textContent);
    reply = null;
    setState("standby");
  } else if (event.text) {          // other message types carry nothing to print
    if (event.type === "error") { reply = null; setState("error"); }
    addLine("System", event.text);
  }
}
$("persona").onchange = () => { showFields(); send({ type: "select", name: $("persona").value }); };
$("psave").onclick = () => {
  const profile = Object.fromEntries([...$("fields").querySelectorAll("input")].map((i) => [i.name, i.value]));
  send({ type: "save", name: $("pname").value.trim(), profile });
};
$("stop").onclick = () => { send({ type: "stop" }); reply = null; setState("standby"); };
$("say").onsubmit = (event) => {
  event.preventDefault();
  const message = $("text").value.trim();
  if (!message || reply || socket.readyState !== WebSocket.OPEN) return;
  stopMic();
  addLine("You", message);
  reply = addLine("JARVIS", "");
  setState("thinking");
  send({ type: "chat", text: message });
  $("text").value = "";
};
$("full").onclick = () => document.fullscreenElement ? document.exitFullscreen() : document.documentElement.requestFullscreen();
setInterval(() => { const d = new Date(); $("clockTime").textContent = d.toLocaleTimeString(); $("clockDate").textContent = d.toDateString(); }, 1000);
