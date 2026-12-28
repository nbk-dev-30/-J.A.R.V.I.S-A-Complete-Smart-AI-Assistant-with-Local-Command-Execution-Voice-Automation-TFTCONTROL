// Navigation, notifications, activity, haptics, preferences and shortcuts.
const all = (s) => document.querySelectorAll(s);
const prefs = { speak: true, haptics: true, motion: true, compact: false };
try { Object.assign(prefs, JSON.parse(localStorage.getItem("prefs"))); } catch {}

const buzz = (pattern) => prefs.haptics && navigator.vibrate?.(pattern);
function toast(message) {
  const note = document.createElement("button");
  note.textContent = `${message}  ✕`;
  note.onclick = () => note.remove();
  $("toasts").append(note);
  setTimeout(() => note.remove(), 6000);
}
function record(who, message) {
  if (!message) return;
  const li = document.createElement("li");
  li.textContent = `${new Date().toLocaleTimeString()}  ${who}: ${message}`;
  $("events").prepend(li);
}
const baseAddLine = addLine;
window.addLine = (who, message) => {
  if (message) record(who, message);
  if (who === "System") { toast(message); buzz([80, 60, 80, 60, 80]); }
  return baseAddLine(who, message);
};
window.onActivity = (who, message) => { record(who, message); buzz(30); };

let online;
window.onStatus = (status, ms) => {
  $("ping").textContent = `${Math.round(ms)} ms`;
  $("apis").replaceChildren(...Object.entries(status.configured).map(([name, ok]) => {
    const card = document.createElement("div");
    card.className = "panel";
    card.textContent = `${name}: ${ok ? "Configured" : "Not configured"}`;
    return card;
  }));
};
setInterval(() => {
  const now = socket.readyState === WebSocket.OPEN;
  if (online && !now) toast("Backend disconnected");
  online = now;
  $("net").textContent = `${navigator.onLine ? "Network up" : "Network down"} | Core ${now ? "linked" : "offline"}`;
}, 1000);

function go(view) {
  all(".view").forEach((v) => (v.hidden = v.id !== view));
  all("[data-go]").forEach((b) => b.toggleAttribute("aria-current", b.dataset.go === view));
}
all("[data-go]").forEach((b) => (b.onclick = () => go(b.dataset.go)));
$("collapse").onclick = () => document.body.classList.toggle("collapsed");
$("find").oninput = () => all("#events li").forEach((li) => (li.hidden = !li.textContent.toLowerCase().includes($("find").value.toLowerCase())));

function applyPrefs() {
  document.body.classList.toggle("still", !prefs.motion);
  document.body.classList.toggle("compact", prefs.compact);
}
all("[data-pref]").forEach((box) => {
  box.checked = prefs[box.dataset.pref];
  box.onchange = () => {
    prefs[box.dataset.pref] = box.checked;
    try { localStorage.setItem("prefs", JSON.stringify(prefs)); } catch {}
    applyPrefs();
  };
});
document.addEventListener("click", (e) => e.target.closest("button") && buzz(10));
document.addEventListener("keydown", (e) => {
  if (e.ctrlKey && e.key.toLowerCase() === "k") { e.preventDefault(); go("dashboard"); $("text").focus(); }
  else if (e.key === "Escape") { $("stop").click(); stopMic(); $("toasts").replaceChildren(); }
  else if (e.code === "Space" && e.target === document.body && !$("dashboard").hidden) { e.preventDefault(); $("mic").click(); }
});
go("dashboard");
applyPrefs();
