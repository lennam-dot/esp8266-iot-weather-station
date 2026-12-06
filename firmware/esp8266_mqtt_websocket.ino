#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WebSocketsServer.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>

// Thay thông tin Wi-Fi của bạn trước khi nạp
const char* ssid = "YOUR_WIFI_SSID";
const char* pass = "YOUR_WIFI_PASSWORD";

// ---------- Cấu hình MQTT ----------
const char* MQTT_HOST = "broker.hivemq.com";
const int   MQTT_PORT = 1883;

#define PREFIX    "tram_nhiet_do_iot_demo"
#define T_TEMP    PREFIX "/nhietdo"
#define T_HUM     PREFIX "/doam"
#define T_LED1    PREFIX "/led1/state"
#define T_LED2    PREFIX "/led2/state"
#define T_LED1SET PREFIX "/led1/set"
#define T_LED2SET PREFIX "/led2/set"
#define T_RESET   PREFIX "/reset"
#define T_STATUS  PREFIX "/status"

// ---------- Sơ đồ chân phần cứng ----------
#define DHTPIN   D4
#define DHTTYPE  DHT11

#define LED1_PIN D6   // LED ĐỎ    : sáng khi nhiệt độ > 30 hoặc độ ẩm > 85%
#define LED2_PIN D5   // LED TRẮNG : sáng khi bình thường (<= 30 và <= 85%)
#define BTN1_PIN D7   // Nút nhấn RESET hệ thống
#define BTN2_PIN D3   // Nút nhấn phụ (bật/tắt tay LED TRẮNG)

const float T_HIGH = 30.0;
const float H_HIGH = 85.0;
const float HYST   = 0.0;

DHT dht(DHTPIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);

ESP8266WebServer server(80);
WebSocketsServer ws(81);
WiFiClient espClient;
PubSubClient mqtt(espClient);

struct Button {
  uint8_t pin;
  bool stable;
  bool lastRead;
  unsigned long lastChange;
};

Button btn1 = {BTN1_PIN, HIGH, HIGH, 0};
Button btn2 = {BTN2_PIN, HIGH, HIGH, 0};

bool led1State = false;
bool led2State = false;
int zone = -1;
float curT = NAN, curH = NAN;
float lastMqttT = -100, lastMqttH = -100;
bool wifiOk = false;

unsigned long lastRead = 0;
unsigned long lastMqttPub = 0;
unsigned long lastMqttTry = 0;
const unsigned long DEBOUNCE_MS = 30;

// ===== Trang web Dashboard (WebSocket) =====
const char PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Trạm Quan Trắc IoT (WebSocket + MQTT)</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--tx:#1a1a1a;--mut:#6b7280;--red:#dc2626;--wht:#2563eb;--off:#9ca3af;--rst:#0284c7;--bd:#e5e7eb}
@media (prefers-color-scheme:dark){:root{--bg:#111827;--card:#1f2937;--tx:#f3f4f6;--mut:#9ca3af;--bd:#374151}}
body{margin:0;font-family:system-ui,sans-serif;background:var(--bg);color:var(--tx);padding:16px}
.wrap{max-width:520px;margin:0 auto}
.top{display:flex;justify-content:space-between;align-items:center;margin-bottom:4px}
h1{font-size:20px;margin:0}
#clock{font-size:15px;font-weight:700;color:var(--rst);background:var(--card);padding:4px 10px;border-radius:8px;border:1px solid var(--bd)}
.sub-bar{display:flex;justify-content:space-between;font-size:12px;color:var(--mut);margin-bottom:12px}
.alert{padding:12px;border-radius:10px;font-weight:700;text-align:center;margin-bottom:12px;transition:0.3s}
.alert.safe{background:#dcfce7;color:#166534;border:1px solid #86efac}
.alert.danger{background:#fee2e2;color:#991b1b;border:1px solid #fca5a5;animation:blink 1s infinite}
@keyframes blink{50%{opacity:0.65}}
.row{display:flex;gap:12px;margin-bottom:12px}
.card{flex:1;background:var(--card);border-radius:12px;padding:16px;text-align:center;border:1px solid var(--bd)}
.lb{font-size:13px;color:var(--mut)}
.v{font-size:34px;font-weight:700;margin-top:6px}
button{flex:1;border:0;border-radius:10px;padding:14px 8px;font-size:14px;font-weight:600;color:#fff;background:var(--off);cursor:pointer}
button.on1{background:var(--red)}
button.on2{background:var(--wht)}
button.rst{background:var(--rst)}
.hist-box{background:var(--card);border-radius:12px;padding:14px;border:1px solid var(--bd);margin-top:14px}
.hist-head{display:flex;justify-content:space-between;align-items:center;margin-bottom:10px}
.hist-head h2{font-size:15px;margin:0}
.mini-btn{padding:6px 10px;font-size:12px;border-radius:6px;background:#4b5563;color:#fff;flex:none;margin-left:6px}
.table-wrap{max-height:240px;overflow-y:auto}
table{width:100%;border-collapse:collapse;font-size:13px;text-align:center}
th,td{padding:8px 4px;border-bottom:1px solid var(--bd)}
th{color:var(--mut);font-weight:600;position:sticky;top:0;background:var(--card)}
.tag-ok{color:#16a34a;font-weight:600}
.tag-warn{color:#dc2626;font-weight:700}
</style></head><body><div class="wrap">
<div class="top">
  <h1>Trạm nhiệt độ & độ ẩm</h1>
  <div id="clock">--:--:--</div>
</div>
<div class="sub-bar">
  <span id="st">WS: Đang kết nối…</span>
  <span id="mq">MQTT: Đang kiểm tra…</span>
</div>

<div id="banner" class="alert safe">TRẠNG THÁI: BÌNH THƯỜNG</div>

<div class="row">
  <div class="card"><div class="lb">Nhiệt độ</div><div class="v"><span id="t">--</span>°C</div></div>
  <div class="card"><div class="lb">Độ ẩm</div><div class="v"><span id="h">--</span>%</div></div>
</div>

<div class="row">
  <button id="b1" onclick="tg(1)">LED ĐỎ (D6): TẮT</button>
  <button id="b2" onclick="tg(2)">LED TRẮNG (D5): TẮT</button>
</div>
<div class="row">
  <button class="rst" onclick="rst()">RESET (25.0°C / 50.0%)</button>
  <button id="sndBtn" style="flex:0.6;background:#475569" onclick="toggleSound()">Âm cảnh báo: BẬT</button>
</div>

<div class="hist-box">
  <div class="hist-head">
    <h2>Lịch sử thay đổi (<span id="cnt">0</span>)</h2>
    <div>
      <button class="mini-btn" onclick="exportCSV()">Xuất CSV</button>
      <button class="mini-btn" style="background:#b91c1c" onclick="clearHist()">Xóa</button>
    </div>
  </div>
  <div class="table-wrap">
    <table>
      <thead><tr><th>Thời gian</th><th>Nhiệt độ</th><th>Độ ẩm</th><th>Trạng thái</th></tr></thead>
      <tbody id="histBody"></tbody>
    </table>
  </div>
</div>
</div>

<script>
var ws, s = {1:0, 2:0};
var lastSavedT = null, lastSavedH = null;
var historyData = [];
var soundOn = true;

setInterval(function() {
  var now = new Date();
  document.getElementById('clock').textContent = now.toLocaleTimeString('vi-VN', {hour12:false});
}, 1000);

function playBeep() {
  if (!soundOn) return;
  try {
    var ctx = new (window.AudioContext || window.webkitAudioContext)();
    var osc = ctx.createOscillator();
    osc.type = 'sine';
    osc.frequency.setValueAtTime(880, ctx.currentTime);
    osc.connect(ctx.destination);
    osc.start();
    osc.stop(ctx.currentTime + 0.18);
  } catch(e) {}
}

function toggleSound() {
  soundOn = !soundOn;
  document.getElementById('sndBtn').textContent = 'Âm cảnh báo: ' + (soundOn ? 'BẬT' : 'TẮT');
}

function setBtn(n, v) {
  s[n] = v;
  var b = document.getElementById('b' + n);
  b.className = v ? ('on' + n) : '';
  b.textContent = (n == 1 ? 'LED ĐỎ (D6): ' : 'LED TRẮNG (D5): ') + (v ? 'BẬT' : 'TẮT');
}

function addHistory(timeStr, t, h, isWarn) {
  historyData.unshift({time: timeStr, t: t.toFixed(1), h: h.toFixed(1), warn: isWarn});
  if (historyData.length > 100) historyData.pop();
  document.getElementById('cnt').textContent = historyData.length;
  renderHistory();
}

function renderHistory() {
  var html = '';
  for (var i = 0; i < historyData.length; i++) {
    var r = historyData[i];
    html += '<tr><td>' + r.time + '</td><td>' + r.t + '°C</td><td>' + r.h + '%</td>' +
            '<td class="' + (r.warn ? 'tag-warn' : 'tag-ok') + '">' +
            (r.warn ? 'Vượt ngưỡng' : 'Bình thường') + '</td></tr>';
  }
  document.getElementById('histBody').innerHTML = html;
}

function clearHist() {
  historyData = [];
  lastSavedT = null;
  lastSavedH = null;
  document.getElementById('cnt').textContent = '0';
  renderHistory();
}

function exportCSV() {
  if (historyData.length === 0) return alert('Chưa có dữ liệu lịch sử!');
  var csv = '\uFEFFThoi gian,Nhiet do (C),Do am (%),Trang thai\n';
  for (var i = 0; i < historyData.length; i++) {
    var r = historyData[i];
    csv += r.time + ',' + r.t + ',' + r.h + ',' + (r.warn ? 'Vuot nguong' : 'Binh thuong') + '\n';
  }
  var a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([csv], {type: 'text/csv;charset=utf-8;'}));
  a.download = 'lich_su_nhiet_do.csv';
  a.click();
}

function conn() {
  ws = new WebSocket('ws://' + location.hostname + ':81/');
  ws.onopen = function() { document.getElementById('st').textContent = 'WS: Đã kết nối'; };
  ws.onclose = function() {
    document.getElementById('st').textContent = 'WS: Mất kết nối…';
    setTimeout(conn, 2000);
  };
  ws.onmessage = function(e) {
    var d = JSON.parse(e.data);
    document.getElementById('t').textContent = d.t === null ? '--' : d.t.toFixed(1);
    document.getElementById('h').textContent = d.h === null ? '--' : d.h.toFixed(1);
    document.getElementById('mq').textContent = d.mq ? 'MQTT: Online' : 'MQTT: Offline';
    setBtn(1, d.l1);
    setBtn(2, d.l2);

    if (d.t !== null && d.h !== null) {
      var isWarn = (d.t > 30.0 || d.h > 85.0);
      var bn = document.getElementById('banner');
      if (isWarn) {
        bn.className = 'alert danger';
        bn.textContent = 'CẢNH BÁO: ' + (d.t > 30.0 ? 'Nhiệt độ > 30°C ' : '') + (d.h > 85.0 ? 'Độ ẩm > 85%' : '');
        playBeep();
      } else {
        bn.className = 'alert safe';
        bn.textContent = 'TRẠNG THÁI: BÌNH THƯỜNG';
      }

      var tRound = Number(d.t.toFixed(1));
      var hRound = Number(d.h.toFixed(1));
      if (tRound !== lastSavedT || hRound !== lastSavedH) {
        lastSavedT = tRound;
        lastSavedH = hRound;
        var timeLabel = (d.ts && d.ts.length > 0) ? d.ts : new Date().toLocaleTimeString('vi-VN', {hour12:false});
        addHistory(timeLabel, tRound, hRound, isWarn);
      }
    }
  };
}
function tg(n) {
  if (ws && ws.readyState === 1) ws.send('L' + n + ':' + (s[n] ? 0 : 1));
}
function rst() {
  if (ws && ws.readyState === 1) ws.send('RST');
}
conn();
</script></body></html>
)rawliteral";

void handleRoot() {
  server.send_P(200, "text/html", PAGE);
}

void drawBaseScreen() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Nhiet do:");
  lcd.setCursor(0, 1);
  lcd.print("Do am:");
}

void displayValues(float t, float h) {
  lcd.setCursor(10, 0);
  lcd.print(t, 1);
  lcd.print((char)223);
  lcd.print("C ");

  lcd.setCursor(8, 1);
  lcd.print(h, 1);
  lcd.print("%  ");
}

String getTimeString() {
  time_t now = time(nullptr);
  if (now < 100000) return "";
  struct tm* t = localtime(&now);
  char buf[16];
  snprintf(buf, sizeof(buf), "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec);
  return String(buf);
}

void broadcastWS(int num = -1) {
  char tb[12], hb[12], buf[140];
  if (isnan(curT)) strcpy(tb, "null"); else dtostrf(curT, 1, 1, tb);
  if (isnan(curH)) strcpy(hb, "null"); else dtostrf(curH, 1, 1, hb);
  String ts = getTimeString();
  snprintf(buf, sizeof(buf), "{\"t\":%s,\"h\":%s,\"l1\":%d,\"l2\":%d,\"mq\":%d,\"ts\":\"%s\"}",
           tb, hb, led1State ? 1 : 0, led2State ? 1 : 0, mqtt.connected() ? 1 : 0, ts.c_str());
  if (num < 0) ws.broadcastTXT(buf);
  else ws.sendTXT(num, buf);
}

void publishMqttLeds() {
  if (!mqtt.connected()) return;
  mqtt.publish(T_LED1, led1State ? "1" : "0", true);
  mqtt.publish(T_LED2, led2State ? "1" : "0", true);
}

void publishMqttSensors(bool force = false) {
  if (!mqtt.connected() || isnan(curT) || isnan(curH)) return;
  if (force || curT != lastMqttT || curH != lastMqttH || millis() - lastMqttPub > 30000) {
    char buf[10];
    dtostrf(curT, 1, 1, buf);
    mqtt.publish(T_TEMP, buf, true);
    dtostrf(curH, 1, 1, buf);
    mqtt.publish(T_HUM, buf, true);
    lastMqttT = curT;
    lastMqttH = curH;
    lastMqttPub = millis();
  }
}

void setLeds(bool l1, bool l2) {
  led1State = l1;
  led2State = l2;
  digitalWrite(LED1_PIN, led1State);
  digitalWrite(LED2_PIN, led2State);
  publishMqttLeds();
  if (wifiOk) broadcastWS();
}

void resetSystem() {
  curT = 25.0;
  curH = 50.0;
  drawBaseScreen();
  displayValues(curT, curH);

  zone = -1;
  setLeds(false, true);
  publishMqttSensors(true);

  lastRead = millis();
}

void onWsEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  if (type == WStype_CONNECTED) {
    broadcastWS(num);
  } else if (type == WStype_TEXT) {
    if (length >= 3 && strncmp((char*)payload, "RST", 3) == 0) {
      resetSystem();
    } else if (length >= 4) {
      bool on = (payload[3] == '1');
      if (payload[0] == 'L' && payload[1] == '1') {
        setLeds(on, on ? false : led2State);
      } else if (payload[0] == 'L' && payload[1] == '2') {
        setLeds(on ? false : led1State, on);
      }
    }
  }
}

void onMqttMessage(char* topic, byte* payload, unsigned int len) {
  String msg;
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  msg.trim();
  msg.toUpperCase();
  bool on = (msg == "1" || msg == "ON" || msg == "TRUE");

  if (strcmp(topic, T_LED1SET) == 0) {
    setLeds(on, on ? false : led2State);
  } else if (strcmp(topic, T_LED2SET) == 0) {
    setLeds(on ? false : led1State, on);
  } else if (strcmp(topic, T_RESET) == 0 && on) {
    resetSystem();
  }
}

void mqttReconnect() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (millis() - lastMqttTry < 5000) return;
  lastMqttTry = millis();

  String cid = "esp8266-" + String(ESP.getChipId(), HEX);
  if (mqtt.connect(cid.c_str(), NULL, NULL, T_STATUS, 0, true, "offline")) {
    mqtt.subscribe(T_LED1SET);
    mqtt.subscribe(T_LED2SET);
    mqtt.subscribe(T_RESET);
    mqtt.publish(T_STATUS, "online", true);
    publishMqttLeds();
    lastMqttT = -100;
    lastMqttH = -100;
    publishMqttSensors(true);
    broadcastWS();
  }
}

bool buttonPressed(Button &b) {
  bool r = digitalRead(b.pin);
  if (r != b.lastRead) {
    b.lastRead = r;
    b.lastChange = millis();
  }
  if (millis() - b.lastChange > DEBOUNCE_MS && r != b.stable) {
    b.stable = r;
    if (b.stable == LOW) return true;
  }
  return false;
}

void updateZone(float t, float h) {
  int newZone;
  if (t > T_HIGH || h > H_HIGH) {
    newZone = 1;
  } else if (zone == 1 && (t > T_HIGH - HYST || h > H_HIGH - HYST)) {
    newZone = 1;
  } else {
    newZone = 0;
  }

  if (newZone != zone) {
    zone = newZone;
    setLeds(zone == 1, zone == 0);
  }
}

void readDHT() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    curT = NAN;
    curH = NAN;
    lcd.setCursor(10, 0);
    lcd.print("Loi    ");
    lcd.setCursor(8, 1);
    lcd.print("Loi    ");
    if (wifiOk) broadcastWS();
    return;
  }

  curT = t;
  curH = h;
  displayValues(t, h);

  updateZone(t, h);
  publishMqttSensors(false);
  if (wifiOk) broadcastWS();
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(LED1_PIN, OUTPUT);
  pinMode(LED2_PIN, OUTPUT);
  digitalWrite(LED1_PIN, LOW);
  digitalWrite(LED2_PIN, LOW);

  pinMode(BTN1_PIN, INPUT_PULLUP);
  pinMode(BTN2_PIN, INPUT_PULLUP);

  Wire.begin(D2, D1);
  dht.begin();

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Ket noi WiFi...");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(500);
    Serial.print(".");
  }

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);

  lcd.clear();
  if (WiFi.status() == WL_CONNECTED) {
    wifiOk = true;
    configTime(7 * 3600, 0, "pool.ntp.org", "time.nist.gov");

    server.on("/", handleRoot);
    server.begin();
    ws.begin();
    ws.onEvent(onWsEvent);

    mqttReconnect();

    Serial.println();
    Serial.print("Web IP: http://");
    Serial.println(WiFi.localIP());

    lcd.setCursor(0, 0);
    lcd.print(WiFi.localIP().toString());
    lcd.setCursor(0, 1);
    lcd.print(mqtt.connected() ? "WS + MQTT OK" : "WS OK, MQTT loi");
    delay(5000);
  } else {
    lcd.setCursor(0, 0);
    lcd.print("WiFi loi");
    lcd.setCursor(0, 1);
    lcd.print("Sai ten/mat khau");
    delay(2500);
  }

  drawBaseScreen();
  lastRead = millis();
}

void loop() {
  if (wifiOk) {
    server.handleClient();
    ws.loop();
    if (!mqtt.connected()) mqttReconnect();
    mqtt.loop();
  }

  if (millis() - lastRead >= 2000) {
    lastRead = millis();
    readDHT();
  }

  if (buttonPressed(btn1)) {
    resetSystem();
  }

  if (buttonPressed(btn2)) {
    bool on = !led2State;
    setLeds(on ? false : led1State, on);
  }
}
