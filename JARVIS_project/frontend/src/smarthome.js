// Smart Home view: live ESP32 state, controls, weather and news over /devices.
(() => {
  const SCENES = {
    morning: ["turn_on_light", "colour_strip_warm", "set_brightness_100"],
    night: ["turn_off_light", "colour_strip_off"],
    movie: ["turn_off_light", "colour_strip_blue", "set_brightness_25"],
    relax: ["theme_relaxation"],
    off: ["turn_off_light", "turn_off_fan", "colour_strip_off"],
  };
  let link, last = {};
  const run = (tool) => link?.readyState === WebSocket.OPEN && link.send(JSON.stringify({ tool }));

  all("#home [data-tool]").forEach((b) => (b.onclick = () => run(b.dataset.tool)));
  all("#home [data-scene]").forEach((b) => (b.onclick = () => SCENES[b.dataset.scene].forEach(run)));
  all("#home .pick").forEach((s) => (s.onchange = () => { if (s.value) run(s.value); s.value = ""; }));

  function show(data) {
    const d = data.devices;
    all("#home fieldset").forEach((f) => (f.disabled = !data.online));
    $("homeStatus").textContent = data.online ? "ESP32 connected" : "ESP32 not connected";
    $("espLink").textContent = `ESP32: ${data.online ? "connected" : "not connected"}`;
    $("lightState").textContent = `Light: ${d ? (d.light ? "ON" : "OFF") : "unknown"}`;
    $("fanState").textContent = `Fan: ${d ? (d.fan ? "ON" : "OFF") : "unknown"}`;
    $("stripState").textContent = "Strip: " + (!d ? "unknown" : !d.rgb_on ? "OFF" :
      `${d.effect || `RGB ${d.r}, ${d.g}, ${d.b}`} at ${d.brightness}%`);
    // Log changes from any source: touchscreen, ESP32 voice, dashboard or AI.
    for (const key of ["light", "fan"]) {
      if (d && last.devices && d[key] !== last.devices[key]) record("Device", `${key} ${d[key] ? "on" : "off"}`);
    }
    const w = data.weather;
    if (w) $("weatherNow").textContent = `${w.temperature} °C, ${w.humidity}% humidity, ${w.condition}`;
    if (data.news) {
      $("headlines").replaceChildren(...data.news.headlines.map((title) => {
        const li = document.createElement("li");
        li.textContent = title;
        return li;
      }));
    }
    last = data;
  }

  function connect() {
    link = new WebSocket(`ws://${location.host}/devices`);
    link.onmessage = ({ data }) => {
      const message = JSON.parse(data);
      if (!message.tool) return show(message);
      if (message.result !== "SUCCESS") toast(`ESP32: ${message.result}`);
    };
    link.onclose = () => { show({ ...last, online: false, devices: null }); setTimeout(connect, 3000); };
  }
  connect();
})();
