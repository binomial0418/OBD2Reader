#ifndef DASHBOARD_H
#define DASHBOARD_H

#include <Arduino.h>

// Web Dashboard HTML (Minified)
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>ESP32 OBDII Gateway</title>
  <style>
    body{font-family:sans-serif;background:#1a1a1a;color:#fff;margin:0;padding:20px}
    h2{text-align:center;color:#4CAF50}
    .status-bar{display:flex;justify-content:space-between;background:#333;padding:10px;border-radius:5px;margin-bottom:20px;font-size:0.9em}
    .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));gap:15px}
    .card{background:#2d2d2d;padding:15px;border-radius:10px;text-align:center;box-shadow:0 4px 6px rgba(0,0,0,0.3)}
    .card h3{margin:0 0 10px;font-size:1em;color:#aaa}
    .val{font-size:1.8em;font-weight:bold;color:#4CAF50}
    .unit{font-size:0.8em;color:#888}
    .warn{color:#ff4444}
    .door-grid{display:grid;grid-template-areas:". f ." "l c r" ". b .";gap:5px;width:100px;margin:0 auto}
    .d-box{width:30px;height:30px;background:#444;border:1px solid #666}
    .open{background:#ff4444}
    .tpms-grid{display:grid;grid-template-columns:1fr 1fr;gap:5px;font-size:0.9em}
  </style>
</head>
<body>
  <h2>ESP32 OBDII Gateway</h2>
  <div class="status-bar">
    <span id="wifi">WiFi: ...</span>
    <span id="mqtt">MQTT: ...</span>
  </div>
  <div class="grid">
    <div class="card"><h3>RPM</h3><div class="val" id="rpm">0</div><span class="unit">rpm</span></div>
    <div class="card"><h3>Speed</h3><div class="val" id="speed">0</div><span class="unit">km/h</span></div>
    <div class="card"><h3>Fuel</h3><div class="val" id="fuel">0</div><span class="unit">%</span></div>
    <div class="card"><h3>Mileage</h3><div class="val" id="dist">0</div><span class="unit">km</span></div>
    <div class="card">
        <h3>TPMS (psi)</h3>
        <div class="tpms-grid">
            <div>FL: <span id="tfl">--</span></div><div>FR: <span id="tfr">--</span></div>
            <div>RL: <span id="trl">--</span></div><div>RR: <span id="trr">--</span></div>
        </div>
    </div>
    <div class="card">
        <h3>Doors</h3>
        <div class="door-grid">
            <div class="d-box" style="grid-area:f" id="dt"></div>
            <div class="d-box" style="grid-area:l" id="dfl"></div>
            <div class="d-box" style="grid-area:c;background:transparent;border:none"></div>
            <div class="d-box" style="grid-area:r" id="dfr"></div>
            <div class="d-box" style="grid-area:b;display:flex">
                <div class="d-box" id="drl"></div><div class="d-box" id="drr"></div>
            </div>
        </div>
    </div>
  </div>
<script>
setInterval(()=>{
  fetch('/data').then(r=>r.json()).then(d=>{
    document.getElementById('rpm').innerText=d.rpm;
    document.getElementById('speed').innerText=d.speed;
    document.getElementById('fuel').innerText=d.fuel_level.toFixed(1);
    document.getElementById('dist').innerText=(d.odometer).toFixed(0);
    
    document.getElementById('tfl').innerText=d.tpms.fl.toFixed(1);
    document.getElementById('tfr').innerText=d.tpms.fr.toFixed(1);
    document.getElementById('trl').innerText=d.tpms.rl.toFixed(1);
    document.getElementById('trr').innerText=d.tpms.rr.toFixed(1);

    const setD=(id,s)=>document.getElementById(id).className=s?'d-box open':'d-box';
    setD('dfl',d.doors.fl_open); setD('dfr',d.doors.fr_open);
    setD('drl',d.doors.rl_open); setD('drr',d.doors.rr_open);
    setD('dt',d.doors.trunk);
    
    document.getElementById('wifi').innerText = 'WiFi: OK';
  }).catch(()=>{
    document.getElementById('wifi').innerText = 'WiFi: Disconnected';
  });
}, 500);
</script>
</body>
</html>
)rawliteral";

#endif
