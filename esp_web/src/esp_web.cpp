/*
  esp_web.cpp — Soil Sensor BLE Gateway (AP Mode)
  ---------------------------------------------------
  - ESP32 เปิดเป็น WiFi Access Point ชื่อ "SoilGateway"
  - เข้าเว็บที่ http://192.168.4.1/
  - หน้าเว็บแสดง "อุปกรณ์ที่สแกนพบ" พร้อมปุ่ม Add
  - กด Add แล้วอุปกรณ์จะย้ายไปส่วน "กำลังติดตาม"
  - BLE scan วิ่งใน FreeRTOS Task แยก ไม่บล็อก Web Server
*/
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <WiFi.h>
#include <WebServer.h>
#include <map>
#include <set>

// ==============================================================
//  WiFi AP ตั้งค่า
// ==============================================================
const char* AP_SSID     = "Soil";
const char* AP_PASSWORD = "12345678";  // อย่างน้อย 8 ตัว (หรือใส่ "" เพื่อไม่มีรหัส)
// ==============================================================

BLEScan*   pBLEScan;
WebServer  server(80);
SemaphoreHandle_t dataMutex;

// โครงสร้างข้อมูลเซนเซอร์
struct SensorData {
  String        id;
  int           soil;
  int           rssi;
  unsigned long lastSeen;
};

// อุปกรณ์ที่สแกนเจอทั้งหมด (discovered แต่ยังไม่ได้ add)
std::map<String, SensorData> discoveredMap;

// อุปกรณ์ที่ผู้ใช้กด Add แล้ว (กำลังติดตาม)
std::map<String, SensorData> monitoredMap;

// -------------------------------------------------------------------
// BLE Callback
// -------------------------------------------------------------------
class SoilScanCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) {
    if (!dev.haveName()) return;
    String name = dev.getName().c_str();
    if (name.indexOf("SoilSensor_") < 0) return;
    if (!dev.haveManufacturerData()) return;

    std::string raw = dev.getManufacturerData();
    if (raw.length() < 4) return;
    if ((uint8_t)raw[0] != 0x01 || (uint8_t)raw[1] != 0x02) return;

    uint16_t soil = ((uint8_t)raw[2] << 8) | (uint8_t)raw[3];
    String   id   = name.substring(11);

    SensorData sd = { id, (int)soil, dev.getRSSI(), millis() };

    xSemaphoreTake(dataMutex, portMAX_DELAY);
    discoveredMap[id] = sd;
    // ถ้า add แล้ว ให้อัปเดตค่าในฝั่ง monitored ด้วย
    if (monitoredMap.count(id)) {
      monitoredMap[id] = sd;
    }
    xSemaphoreGive(dataMutex);
  }
};

// -------------------------------------------------------------------
// FreeRTOS Task: BLE Scanner (Core 0)
// -------------------------------------------------------------------
void bleScanTask(void* param) {
  for (;;) {
    pBLEScan->start(5, false); // scan 5 วินาที
    pBLEScan->clearResults();
    vTaskDelay(pdMS_TO_TICKS(1000)); // พัก 1 วินาทีก่อนรอบถัดไป
  }
}

// -------------------------------------------------------------------
// API: GET /api/data  → JSON ทั้งหมด (ใช้สำหรับ AJAX polling)
// -------------------------------------------------------------------
void handleApiData() {
  String json = "{";

  // ---- Discovered (ยังไม่ add) ----
  json += "\"discovered\":[";
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  bool first = true;
  for (auto& kv : discoveredMap) {
    if (monitoredMap.count(kv.first)) continue; // ข้ามถ้า add แล้ว
    if (!first) json += ",";
    unsigned long age = (millis() - kv.second.lastSeen) / 1000;
    json += "{\"id\":\"" + kv.second.id + "\","
            "\"soil\":" + String(kv.second.soil) + ","
            "\"rssi\":" + String(kv.second.rssi) + ","
            "\"age\":"  + String(age) + "}";
    first = false;
  }
  json += "],";

  // ---- Monitored (add แล้ว) ----
  json += "\"monitored\":[";
  first = true;
  for (auto& kv : monitoredMap) {
    if (!first) json += ",";
    unsigned long age = (millis() - kv.second.lastSeen) / 1000;
    int pct = constrain(map(kv.second.soil, 300, 800, 0, 100), 0, 100);
    json += "{\"id\":\"" + kv.second.id + "\","
            "\"soil\":" + String(kv.second.soil) + ","
            "\"rssi\":" + String(kv.second.rssi) + ","
            "\"pct\":"  + String(pct) + ","
            "\"age\":"  + String(age) + "}";
    first = false;
  }
  json += "]}";
  xSemaphoreGive(dataMutex);

  server.send(200, "application/json", json);
}

// -------------------------------------------------------------------
// API: POST /api/add?id=XXXX
// -------------------------------------------------------------------
void handleApiAdd() {
  if (!server.hasArg("id")) { server.send(400, "text/plain", "Missing id"); return; }
  String id = server.arg("id");

  xSemaphoreTake(dataMutex, portMAX_DELAY);
  if (discoveredMap.count(id)) {
    monitoredMap[id] = discoveredMap[id];
  }
  xSemaphoreGive(dataMutex);

  server.send(200, "text/plain", "OK");
}

// -------------------------------------------------------------------
// API: POST /api/remove?id=XXXX
// -------------------------------------------------------------------
void handleApiRemove() {
  if (!server.hasArg("id")) { server.send(400, "text/plain", "Missing id"); return; }
  String id = server.arg("id");

  xSemaphoreTake(dataMutex, portMAX_DELAY);
  monitoredMap.erase(id);
  xSemaphoreGive(dataMutex);

  server.send(200, "text/plain", "OK");
}

// -------------------------------------------------------------------
// หน้าหลัก — HTML + CSS + JS (Single Page App)
// -------------------------------------------------------------------
void handleRoot() {
  const String html = R"rawhtml(<!DOCTYPE html>
<html lang="th">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>🌱 Soil Gateway</title>
<style>
  @import url('https://fonts.googleapis.com/css2?family=Inter:wght@300;400;600;700;800&display=swap');
  *,*::before,*::after{box-sizing:border-box;margin:0;padding:0}
  :root{
    --bg:#0d1117;--surface:rgba(255,255,255,.05);--border:rgba(255,255,255,.1);
    --green:#4ade80;--teal:#2dd4bf;--accent:#38bdf8;
    --text:#e2e8f0;--muted:#64748b;
  }
  body{font-family:'Inter',sans-serif;background:var(--bg);color:var(--text);min-height:100vh;padding:1.5rem}
  header{text-align:center;padding:1.5rem 0 2.5rem}
  header h1{font-size:1.8rem;font-weight:800;background:linear-gradient(90deg,var(--green),var(--teal));-webkit-background-clip:text;-webkit-text-fill-color:transparent}
  header p{color:var(--muted);font-size:.85rem;margin-top:.3rem}
  .layout{display:grid;grid-template-columns:320px 1fr;gap:1.5rem;max-width:1200px;margin:0 auto}
  @media(max-width:800px){.layout{grid-template-columns:1fr}}
  /* ---- Panel ---- */
  .panel{background:var(--surface);border:1px solid var(--border);border-radius:16px;padding:1.2rem}
  .panel-title{font-size:.72rem;font-weight:700;letter-spacing:1.5px;text-transform:uppercase;color:var(--muted);margin-bottom:1rem;display:flex;align-items:center;gap:.5rem}
  .badge{background:var(--border);border-radius:999px;padding:.15rem .55rem;font-size:.7rem;color:var(--text)}
  /* ---- Discover row ---- */
  .disc-item{display:flex;align-items:center;justify-content:space-between;padding:.7rem .8rem;border-radius:10px;margin-bottom:.5rem;background:rgba(255,255,255,.03);border:1px solid var(--border);transition:background .2s}
  .disc-item:hover{background:rgba(255,255,255,.07)}
  .disc-id{font-size:.82rem;font-weight:600;color:var(--accent);word-break:break-all}
  .disc-meta{font-size:.7rem;color:var(--muted);margin-top:.2rem}
  .btn-add{background:linear-gradient(135deg,var(--green),var(--teal));border:none;color:#000;font-weight:700;font-size:.75rem;padding:.4rem .9rem;border-radius:8px;cursor:pointer;transition:opacity .2s;white-space:nowrap}
  .btn-add:hover{opacity:.8}
  .empty-disc{color:var(--muted);font-size:.85rem;text-align:center;padding:1.5rem 0}
  /* ---- Monitor cards ---- */
  .cards{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:1rem}
  .card{background:var(--surface);border:1px solid var(--border);border-radius:16px;padding:1.4rem;position:relative;transition:transform .2s,box-shadow .2s}
  .card:hover{transform:translateY(-3px);box-shadow:0 10px 28px rgba(0,0,0,.4)}
  .card-dot{width:9px;height:9px;border-radius:50%;background:var(--green);box-shadow:0 0 6px var(--green);animation:blink 2s infinite;display:inline-block;margin-right:.5rem}
  @keyframes blink{0%,100%{opacity:1}50%{opacity:.3}}
  .card-label{font-size:.68rem;color:var(--muted);font-weight:600;letter-spacing:1px;text-transform:uppercase}
  .card-id{font-size:.82rem;font-weight:600;color:var(--accent);margin-top:.1rem;word-break:break-all}
  .card-soil{font-size:3rem;font-weight:800;color:#fff;letter-spacing:-1px;margin:.8rem 0 .15rem}
  .card-unit{font-size:.78rem;color:var(--muted)}
  .bar-wrap{background:rgba(255,255,255,.08);border-radius:999px;height:7px;margin:1rem 0 .4rem;overflow:hidden}
  .bar-fill{height:100%;border-radius:999px;background:linear-gradient(90deg,var(--green),var(--teal));transition:width .6s ease}
  .card-meta{display:flex;justify-content:space-between;font-size:.7rem;color:var(--muted)}
  .btn-remove{position:absolute;top:.8rem;right:.8rem;background:rgba(239,68,68,.15);border:1px solid rgba(239,68,68,.3);color:#f87171;font-size:.65rem;font-weight:600;padding:.25rem .6rem;border-radius:6px;cursor:pointer;transition:background .2s}
  .btn-remove:hover{background:rgba(239,68,68,.3)}
  .empty-mon{grid-column:1/-1;text-align:center;color:var(--muted);padding:3rem 0;font-size:.9rem}
  .spin{display:inline-block;animation:spin 1s linear infinite;margin-right:.4rem}
  @keyframes spin{to{transform:rotate(360deg)}}
  footer{text-align:center;margin-top:2.5rem;font-size:.72rem;color:var(--muted)}
</style>
</head>
<body>
<header>
  <h1>🌱 Soil Sensor Gateway</h1>
  <p>Connect to <strong>SoilGateway</strong> WiFi → browse to <strong>192.168.4.1</strong></p>
</header>

<div class="layout">
  <!-- Sidebar: Discovered -->
  <aside>
    <div class="panel">
      <div class="panel-title">📡 อุปกรณ์ที่สแกนพบ <span class="badge" id="disc-count">0</span></div>
      <div id="disc-list"><div class="empty-disc"><span class="spin">⟳</span>กำลังสแกน...</div></div>
    </div>
  </aside>

  <!-- Main: Monitored -->
  <main>
    <div class="panel-title" style="margin-bottom:.8rem;padding:0 .2rem">
      📊 กำลังติดตาม <span class="badge" id="mon-count">0</span>
    </div>
    <div class="cards" id="mon-grid">
      <div class="empty-mon">⬅️ เลือกอุปกรณ์จากรายการซ้ายมือแล้วกด <strong>Add</strong></div>
    </div>
  </main>
</div>
<footer>Tri-U 2026 — ESP32 BLE → WiFi AP Gateway</footer>

<script>
function addDevice(id){
  fetch('/api/add?id='+encodeURIComponent(id),{method:'POST'}).then(()=>refresh());
}
function removeDevice(id){
  fetch('/api/remove?id='+encodeURIComponent(id),{method:'POST'}).then(()=>refresh());
}

function refresh(){
  fetch('/api/data').then(r=>r.json()).then(data=>{

    // ---- Discovered list ----
    const discEl = document.getElementById('disc-list');
    document.getElementById('disc-count').textContent = data.discovered.length;
    if(data.discovered.length===0){
      discEl.innerHTML='<div class="empty-disc"><span class="spin">⟳</span>กำลังสแกน...</div>';
    } else {
      discEl.innerHTML = data.discovered.map(d=>`
        <div class="disc-item">
          <div>
            <div class="disc-id">${d.id}</div>
            <div class="disc-meta">Soil: ${d.soil} &nbsp;|&nbsp; RSSI: ${d.rssi} dBm &nbsp;|&nbsp; ${d.age}s ที่แล้ว</div>
          </div>
          <button class="btn-add" onclick="addDevice('${d.id}')">+ Add</button>
        </div>`).join('');
    }

    // ---- Monitored cards ----
    const monEl = document.getElementById('mon-grid');
    document.getElementById('mon-count').textContent = data.monitored.length;
    if(data.monitored.length===0){
      monEl.innerHTML='<div class="empty-mon">⬅️ เลือกอุปกรณ์จากรายการซ้ายมือแล้วกด <strong>Add</strong></div>';
    } else {
      monEl.innerHTML = data.monitored.map(d=>`
        <div class="card">
          <button class="btn-remove" onclick="removeDevice('${d.id}')">✕ Remove</button>
          <div class="card-label"><span class="card-dot"></span>SoilSensor</div>
          <div class="card-id">${d.id}</div>
          <div class="card-soil">${d.soil}</div>
          <div class="card-unit">Raw ADC Value</div>
          <div class="bar-wrap"><div class="bar-fill" style="width:${d.pct}%"></div></div>
          <div class="card-meta">
            <span>~${d.pct}% moisture</span>
            <span>${d.rssi} dBm</span>
          </div>
          <div class="card-meta" style="margin-top:.3rem">
            <span>อัปเดตเมื่อ ${d.age}s ที่แล้ว</span>
          </div>
        </div>`).join('');
    }
  }).catch(()=>{});
}

// ดึงข้อมูลทุก 3 วินาที (ไม่ refresh ทั้งหน้า)
refresh();
setInterval(refresh, 3000);
</script>
</body>
</html>)rawhtml";

  server.send(200, "text/html; charset=utf-8", html);
}

void handleNotFound() {
  server.send(404, "text/plain", "Not Found");
}

// -------------------------------------------------------------------
// Setup
// -------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(300);

  dataMutex = xSemaphoreCreateMutex();

  // --- ตั้ง ESP32 เป็น WiFi Access Point ---
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  Serial.printf("\n[WiFi AP] SSID: %s | IP: %s\n",
                AP_SSID, WiFi.softAPIP().toString().c_str());

  // --- Web Server Routes ---
  server.on("/",           HTTP_GET,  handleRoot);
  server.on("/api/data",   HTTP_GET,  handleApiData);
  server.on("/api/add",    HTTP_POST, handleApiAdd);
  server.on("/api/remove", HTTP_POST, handleApiRemove);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("[WebServer] เปิดแล้วที่ http://192.168.4.1/");

  // --- BLE ---
  BLEDevice::init("");
  pBLEScan = BLEDevice::getScan();
  pBLEScan->setAdvertisedDeviceCallbacks(new SoilScanCallbacks(), true);
  pBLEScan->setActiveScan(true);
  pBLEScan->setInterval(100);
  pBLEScan->setWindow(99);

  // รัน BLE scan ใน FreeRTOS Task บน Core 0 (Web server อยู่ Core 1)
  xTaskCreatePinnedToCore(
    bleScanTask,  // function
    "BLEscan",    // ชื่อ task
    4096,         // stack size
    NULL,         // parameter
    1,            // priority
    NULL,         // task handle
    0             // core 0
  );

  Serial.println("[BLE] Scanner task เริ่มทำงานบน Core 0");
}

// -------------------------------------------------------------------
// Loop: Web server อยู่ Core 1 (default Arduino loop core)
// -------------------------------------------------------------------
void loop() {
  server.handleClient();
  delay(1);
}
