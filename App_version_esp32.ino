
// OLED: VCC->3V3, GND->GND, SDA->GPIO21, SCL->GPIO22

#define USE_BT 0   

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#if USE_BT
#include <BluetoothSerial.h>
BluetoothSerial SerialBT;
#endif

// ---- SETTINGS ----
const char* WIFI_SSID = "";   
const char* WIFI_PASS = "";
const char* CITY = "Dubai";
const char* LAT = "25.20";
const char* LON = "55.27";

Adafruit_SSD1306 display(128, 64, &Wire, -1);
WebServer server(80);

int screen = 1;               // 0 timer, 1 eyes, 2 weather
int eyeStyle = 0;             // 0 classic, 1 angry, 2 happy, 3 round, 4 sleepy, 5 heart
bool running = false, paused = false;
unsigned long leftMs = 0, lastTick = 0, doneUntil = 0, lastDraw = 0, nextWeather = 0;
bool haveWeather = false;
float temp = 0;
int humidity = 0, code = 0;

const char PAGE[] PROGMEM = R"HTML(<!doctype html><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="apple-mobile-web-app-capable" content="yes"><meta name="theme-color" content="#1b1640"><title>Buddy</title>
<style>
*{box-sizing:border-box}
body{margin:0 auto;max-width:420px;min-height:100vh;padding:20px;background:#1b1640;color:#f4f1ff;font:16px system-ui,sans-serif}
#face{background:#07060f;border:10px solid #322a6b;border-radius:28px;padding:22px 8px;text-align:center;color:#7df9e0}
#t{font-size:68px;font-weight:800;font-variant-numeric:tabular-nums}
h2{font-size:15px;color:#b9b1e8;margin:22px 0 8px}
.g{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
.four{grid-template-columns:repeat(4,1fr)}
button,input{font:inherit;min-width:0;border:0;border-radius:14px;padding:14px 6px;background:#322a6b;color:inherit}
button:active{transform:scale(.95)}
button.on,.go{background:#ff8fab;color:#1b1640;font-weight:700}
.wide{grid-column:span 2}
</style>
<div id="face"><div id="t">--:--</div><div id="s">Connecting</div></div>
<h2>Timer (minutes)</h2>
<div class="g four"><button onclick="c('timer 5')">5</button><button onclick="c('timer 15')">15</button><button onclick="c('timer 25')">25</button><button onclick="c('timer 45')">45</button></div>
<div class="g" style="margin-top:8px"><input id="m" type="number" min="1" max="180" placeholder="Custom" aria-label="Custom minutes"><button class="go wide" onclick="c('timer '+m.value)">Start timer</button></div>
<div class="g" style="margin-top:8px"><button class="wide" onclick="c('pause')">Pause / resume</button><button onclick="c('reset')">Reset</button></div>
<h2>Show on buddy</h2>
<div class="g" id="views"><button onclick="pick(this);c('show 0')">⏱️ Timer</button><button class="on" onclick="pick(this);c('show 1')">👀 Eyes</button><button onclick="pick(this);c('show 2')">⛅ Weather</button></div>
<h2>Eye style</h2>
<div class="g" id="styles"><button class="on" onclick="eye(this,0)">🙂 Classic</button><button onclick="eye(this,1)">😠 Angry</button><button onclick="eye(this,2)">😊 Happy</button><button onclick="eye(this,3)">😳 Round</button><button onclick="eye(this,4)">😴 Sleepy</button><button onclick="eye(this,5)">😍 Heart</button></div>
<script>
function pick(b){for(const x of b.parentNode.children)x.classList.toggle('on',x===b)}
function eye(b,n){pick(b);pick(views.children[1]);c('eyes '+n)}
async function poll(){try{const r=(await(await fetch('/status')).text()).split(' ');
const ready=r[0]==='Ready';t.textContent=ready?'00:00':r[0];
s.textContent=ready?'Ready':r[1]?'Paused':'Counting down'}catch(e){s.textContent='Not connected'}}
async function c(x){if(x.startsWith('timer'))pick(views.children[0]);try{await fetch('/cmd?c='+encodeURIComponent(x))}catch(e){}poll()}
setInterval(poll,1000);poll()
</script>)HTML";

void center(const String& t, int y, int size = 1) {
  display.setTextSize(size);
  display.setCursor((128 - (int)t.length() * 6 * size) / 2, y);
  display.print(t);
}

void drawEye(int x, bool isLeft, int style, int off) {
  const int y = 21;
  if (style == 2) {
    for (int i = 0; i < 3; i++) {
      display.drawLine(x, y + 16 + i, x + 11, y + 4 + i, 1);
      display.drawLine(x + 11, y + 4 + i, x + 22, y + 16 + i, 1);
    }
  } else if (style == 3) {
    display.fillCircle(x + 11, y + 11, 12, 1);
    display.fillCircle(x + 11 + off, y + 11, 6, 0);
  } else if (style == 5) {
    display.fillCircle(x + 6, y + 8, 6, 1);
    display.fillCircle(x + 16, y + 8, 6, 1);
    display.fillTriangle(x, y + 11, x + 22, y + 11, x + 11, y + 23, 1);
  } else {
    display.fillRoundRect(x, y, 22, 22, 7, 1);
    display.fillCircle(x + 11 + off, y + (style == 0 ? 11 : 14), 5, 0);
    if (style == 1) {
      if (isLeft) display.fillTriangle(x - 1, y - 1, x + 23, y - 1, x + 23, y + 9, 0);
      else display.fillTriangle(x - 1, y - 1, x + 23, y - 1, x - 1, y + 9, 0);
    }
    if (style == 4) display.fillRect(x, y, 22, 10, 0);
  }
}

void drawEyes(int style) {
  unsigned long now = millis();
  const int looks[4] = {0, 5, 0, -5};
  int off = looks[(now / 900) % 4];
  display.fillRect(0, 5, 128, 5, 1);
  if (now % 3500 < 160) {
    display.drawLine(30, 31, 52, 31, 1);
    display.drawLine(78, 31, 100, 31, 1);
  } else {
    drawEye(30, true, style, off);
    drawEye(78, false, style, off);
  }
}

String timeText() {
  unsigned long s = (leftMs + 999) / 1000;
  char t[12];
  snprintf(t, sizeof(t), "%02lu:%02lu", s / 60, s % 60);
  return t;
}

String sky() {
  if (code == 0) return "Clear";
  if (code <= 3) return "Cloudy";
  if (code <= 48) return "Fog";
  if (code <= 67) return "Rain";
  if (code <= 77) return "Snow";
  if (code <= 82) return "Showers";
  return code >= 95 ? "Storm" : "Snow";
}

void draw() {
  display.clearDisplay();
  if (millis() < doneUntil) {
    drawEyes(2);
    center("TIME'S UP!", 52);
  } else if (screen == 1) {
    drawEyes(eyeStyle);
  } else if (screen == 0) {
    center(running ? timeText() : String("--:--"), 14, 4);
    center(paused ? "PAUSED" : running ? "TIMER" : "SET ON PHONE", 52);
  } else if (haveWeather) {
    center(CITY, 0);
    center(String(temp, 1) + " C", 16, 3);
    center(sky(), 44);
    center("Humidity " + String(humidity) + "%", 56);
  } else {
    center("No weather yet", 28);
  }
  display.display();
}

float field(const String& json, const char* key, int from) {
  int i = json.indexOf(String("\"") + key + "\":", from);
  return i < 0 ? 0 : json.substring(i + strlen(key) + 3).toFloat();
}

void getWeather() {
  nextWeather = millis() + 60000UL;            // retry in 1 minute if it fails
  if (WiFi.status() != WL_CONNECTED) return;
  HTTPClient http;
  http.setTimeout(4000);
  http.begin(String("http://api.open-meteo.com/v1/forecast?latitude=") + LAT + "&longitude=" + LON +
             "&current=temperature_2m,relative_humidity_2m,weather_code");
  if (http.GET() == 200) {
    String json = http.getString();
    int from = json.indexOf("\"current\":{");
    if (from >= 0) {
      temp = field(json, "temperature_2m", from);
      humidity = field(json, "relative_humidity_2m", from);
      code = field(json, "weather_code", from);
      haveWeather = true;
      nextWeather = millis() + 600000UL;       // then every 10 minutes
    }
  }
  http.end();
}

void command(String c) {
  c.trim();
  if (c.startsWith("timer ")) {
    int m = c.substring(6).toInt();
    if (m < 1 || m > 180) return;
    leftMs = m * 60000UL;
    lastTick = millis();
    running = true;
    paused = false;
    doneUntil = 0;
    screen = 0;
  } else if (c == "pause") {
    if (running) paused = !paused;
    lastTick = millis();
  } else if (c == "reset") {
    running = paused = false;
    doneUntil = 0;
  } else if (c.startsWith("show ")) {
    screen = constrain(c.substring(5).toInt(), 0, 2);
  } else if (c.startsWith("eyes ")) {
    eyeStyle = constrain(c.substring(5).toInt(), 0, 5);
    screen = 1;
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(50);
  Wire.begin(21, 22);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) Serial.println("OLED not found");
  display.setTextColor(1);
  display.clearDisplay();
  center("Starting Wi-Fi...", 28);
  display.display();

  if (strlen(WIFI_SSID)) WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long start = millis();
  while (strlen(WIFI_SSID) && WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(250);

  String ip = WiFi.localIP().toString();
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("ProductivityBuddy", "focus1234");
    ip = WiFi.softAPIP().toString();
  }

  server.on("/", []() { server.send_P(200, "text/html", PAGE); });
  server.on("/cmd", []() { command(server.arg("c")); server.send(200, "text/plain", "ok"); });
  server.on("/status", []() {
    server.send(200, "text/plain", running ? timeText() + (paused ? " paused" : "") : String("Ready"));
  });
  server.begin();
#if USE_BT
  SerialBT.begin("ProductivityBuddy");
  SerialBT.setTimeout(50);
#endif

  display.clearDisplay();
  center("Open on phone:", 16);
  center(ip, 34);
  display.display();
  delay(6000);
}

void loop() {
  server.handleClient();
  if (Serial.available()) command(Serial.readStringUntil('\n'));
#if USE_BT
  if (SerialBT.available()) command(SerialBT.readStringUntil('\n'));
#endif
  unsigned long now = millis();
  if (running && !paused) {
    unsigned long passed = now - lastTick;
    lastTick = now;
    if (passed >= leftMs) {
      running = false;
      doneUntil = now + 8000;
    } else leftMs -= passed;
  }
  if ((long)(now - nextWeather) >= 0) getWeather();
  if (millis() - lastDraw >= 100) {
    lastDraw = millis();
    draw();
  }
}
