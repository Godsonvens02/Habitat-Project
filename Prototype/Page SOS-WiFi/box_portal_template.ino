/*
  SOS Mesh box - "portal board" firmware (Habitat Project, Group 4)
  ------------------------------------------------------------------
  Board : ESP32 DevKit (any ESP32 with Wi-Fi). Arduino core for ESP32.
  Role  : opens the "SOS-WiFi" hotspot, shows the 2-button page to phones (captive portal),
          reads the box buttons and the water sensor, and hands every message by wire (UART)
          to the Meshtastic board, which carries it over the LoRa mesh.

  Meshtastic board settings (unmodified firmware, set once with the app or the CLI):
    serial.enabled = true, serial.mode = TEXTMSG, serial.baud = 9600,
    serial.rxd / serial.txd = the pins wired to this board (crossed: our TX -> its RX).
    In TEXTMSG mode, any text line received on the serial port is broadcast as a text message
    on the primary channel, and received text messages come back as "<ShortName>: <text>".

  Message format (one text line, < 200 bytes):
    SOS|<box>|HELP|<id>|n=<people>|<needs>|<note>     call for help (page or red button)
    SOS|<box>|SAFE|<id>|n=0||                          "I'm safe" (page or green button)
    ALARM|<box>|WATER|<id>|level=<raw>                 water sensor alarm
  The rescue post answers:  ACK|<box>|<id>   -> the page shows "Reached the rescue post".

  Wiring (ESP32 DevKit):
    GPIO17 (TX2) -> Meshtastic RX   |  GPIO16 (RX2) <- Meshtastic TX  |  GND <-> GND
    GPIO4  red SOS button to GND    |  GPIO5  green "I'm safe" button to GND
    GPIO34 water level sensor (analog out)
    GPIO25 red LED (+220 ohm)       |  GPIO26 green LED (+220 ohm)    |  GPIO27 buzzer
*/
#include <WiFi.h>
#include <DNSServer.h>
#include <WebServer.h>

// ---------------------------------------------------------------- settings
#define BOX_ID          "B6"
#define AP_SSID         "SOS-WiFi"
#define WIFI_ALWAYS_ON  true      // demo: hotspot always on. Field: false = only during an alert (saves battery)
#define WOKWI_MODE      false     // true = join the Wokwi-GUEST network instead of opening a hotspot (simulator test)
#define MESH_RX 16
#define MESH_TX 17
#define PIN_SOS 4
#define PIN_OK 5
#define PIN_WATER 34
#define PIN_LED_RED 25
#define PIN_LED_GREEN 26
#define PIN_BUZZER 27
#define WATER_THRESHOLD 1800      // raw ADC value (0..4095) above which the water is "high"
#define RATE_LIMIT_MS 30000       // one message per phone every 30 s
#define WIFI_ALERT_MS (6UL * 3600UL * 1000UL)   // hotspot stays on 6 h after an alert

// ---------------------------------------------------------------- page (same file as the clickable mock-up)
const char PAGE[] PROGMEM = R"rawliteral(
__PAGE__
)rawliteral";

// ---------------------------------------------------------------- state
DNSServer dns;
WebServer server(80);
const IPAddress apIP(192, 168, 4, 1);

struct Msg { uint16_t id; uint8_t stage; uint32_t t; };
Msg msgs[24];
uint8_t msgHead = 0;
uint16_t nextId = 1;

struct Seen { uint32_t ip; uint32_t t; };
Seen seen[24];

bool wifiOn = false;
uint32_t wifiUntil = 0;
uint32_t greenUntil = 0, waterHighSince = 0;
bool waterAlarmSent = false;
String meshLine;

// ---------------------------------------------------------------- helpers
String clean(String s, size_t maxLen) {
  s.replace("|", "/"); s.replace("\n", " "); s.replace("\r", " ");
  s.trim();
  if (s.length() > maxLen) s = s.substring(0, maxLen);
  return s;
}

uint16_t newMsg() {
  Msg &m = msgs[msgHead]; msgHead = (msgHead + 1) % 24;
  m.id = nextId++; m.stage = 1; m.t = millis();
  return m.id;
}

Msg *findMsg(uint16_t id) {
  for (auto &m : msgs) if (m.id == id) return &m;
  return nullptr;
}

void beep(int ms) { digitalWrite(PIN_BUZZER, HIGH); delay(ms); digitalWrite(PIN_BUZZER, LOW); }

void sendToMesh(const String &text) {
  Serial2.println(text);                 // Meshtastic TEXTMSG: one line = one text message on the mesh
  Serial.println("[to mesh] " + text);
}

bool rateLimited(uint32_t ip) {
  uint32_t now = millis();
  for (auto &s : seen) if (s.ip == ip && now - s.t < RATE_LIMIT_MS) return true;
  uint8_t oldest = 0;
  for (uint8_t i = 1; i < 24; i++) if (seen[i].t < seen[oldest].t) oldest = i;
  seen[oldest] = {ip, now};
  return false;
}

void startWifi() {
  if (wifiOn) { wifiUntil = millis() + WIFI_ALERT_MS; return; }
#if WOKWI_MODE
  WiFi.begin("Wokwi-GUEST", "", 6);
  while (WiFi.status() != WL_CONNECTED) delay(100);
  Serial.print("Wokwi mode, page at http://"); Serial.println(WiFi.localIP());
#else
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID);                  // open network: no password to type under stress
  dns.start(53, "*", apIP);              // every domain points to the box -> the page pops up (captive portal)
  Serial.println("SOS-WiFi hotspot on, page at http://192.168.4.1");
#endif
  wifiOn = true; wifiUntil = millis() + WIFI_ALERT_MS;
}

void stopWifi() {
  if (!wifiOn || WIFI_ALWAYS_ON) return;
  dns.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF);
  wifiOn = false; Serial.println("Hotspot off (battery saving)");
}

// ---------------------------------------------------------------- web handlers
void handlePage() {
  String page = FPSTR(PAGE);
  page.replace("id=\"boxId\">B6<", String("id=\"boxId\">") + BOX_ID + "<");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", page);
}

void handleRedirect() {                  // phones probe these URLs to detect a captive portal
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "");
}

void handleSos() {
  if (rateLimited((uint32_t)server.client().remoteIP())) { server.send(429, "application/json", "{\"ok\":false}"); return; }
  String type = server.arg("type") == "SAFE" ? "SAFE" : "HELP";
  int people = constrain(server.arg("people").toInt(), 0, 20);
  String needs = clean(server.arg("needs"), 60);
  String note = clean(server.arg("note"), 80);
  uint16_t id = newMsg();
  sendToMesh("SOS|" + String(BOX_ID) + "|" + type + "|" + id + "|n=" + people + "|" + needs + "|" + note);
  digitalWrite(PIN_LED_RED, HIGH); beep(80); digitalWrite(PIN_LED_RED, LOW);
  server.send(200, "application/json", "{\"ok\":true,\"id\":" + String(id) + ",\"box\":\"" + BOX_ID + "\"}");
}

void handleStatus() {
  Msg *m = findMsg(server.arg("id").toInt());
  int stage = 0;
  if (m) {
    stage = m->stage;
    if (stage < 2 && millis() - m->t > 1500) stage = m->stage = 2;   // handed to the mesh
  }
  server.send(200, "application/json", "{\"stage\":" + String(stage) + "}");
}

// ---------------------------------------------------------------- mesh input: "<ShortName>: ACK|B6|12"
void readMesh() {
  while (Serial2.available()) {
    char c = Serial2.read();
    if (c == '\n') {
      String key = String("ACK|") + BOX_ID + "|";
      int p = meshLine.indexOf(key);
      if (p >= 0) {
        uint16_t id = meshLine.substring(p + key.length()).toInt();
        Msg *m = findMsg(id);
        if (m) { m->stage = 3; greenUntil = millis() + 5000; Serial.println("[ack] message " + String(id)); }
      }
      meshLine = "";
    } else if (c != '\r' && meshLine.length() < 240) meshLine += c;
  }
}

// ---------------------------------------------------------------- buttons and water sensor (plan C + prevention)
void readButtons() {
  static uint32_t last = 0;
  if (millis() - last < 400) return;
  if (digitalRead(PIN_SOS) == LOW) {
    last = millis(); uint16_t id = newMsg();
    sendToMesh("SOS|" + String(BOX_ID) + "|HELP|" + id + "|n=1|button|");
    for (int i = 0; i < 3; i++) { digitalWrite(PIN_LED_RED, HIGH); beep(120); digitalWrite(PIN_LED_RED, LOW); delay(120); }
    startWifi();
  } else if (digitalRead(PIN_OK) == LOW) {
    last = millis(); uint16_t id = newMsg();
    sendToMesh("SOS|" + String(BOX_ID) + "|SAFE|" + id + "|n=0|button|");
    digitalWrite(PIN_LED_GREEN, HIGH); beep(60); delay(300); digitalWrite(PIN_LED_GREEN, LOW);
  }
}

void readWater() {
  int raw = analogRead(PIN_WATER);
  if (raw > WATER_THRESHOLD) {
    if (!waterHighSince) waterHighSince = millis();
    if (!waterAlarmSent && millis() - waterHighSince > 3000) {      // 3 s above the threshold: real rise, not a splash
      waterAlarmSent = true; uint16_t id = newMsg();
      sendToMesh("ALARM|" + String(BOX_ID) + "|WATER|" + id + "|level=" + raw);
      startWifi();
      for (int i = 0; i < 10; i++) { digitalWrite(PIN_LED_RED, HIGH); beep(200); digitalWrite(PIN_LED_RED, LOW); delay(200); }
    }
  } else if (waterHighSince && millis() - waterHighSince > 60000) {
    waterHighSince = 0; waterAlarmSent = false;                       // re-arm after the water went down
  }
}

// ---------------------------------------------------------------- setup / loop
void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, MESH_RX, MESH_TX);
  pinMode(PIN_SOS, INPUT_PULLUP); pinMode(PIN_OK, INPUT_PULLUP);
  pinMode(PIN_LED_RED, OUTPUT); pinMode(PIN_LED_GREEN, OUTPUT); pinMode(PIN_BUZZER, OUTPUT);
  server.on("/", handlePage);
  server.on("/sos", HTTP_POST, handleSos);
  server.on("/status", handleStatus);
  for (const char *u : {"/generate_204", "/gen_204", "/hotspot-detect.html", "/connecttest.txt", "/ncsi.txt", "/fwlink", "/redirect"})
    server.on(u, handleRedirect);
  server.onNotFound(handleRedirect);
  server.begin();
  if (WIFI_ALWAYS_ON || WOKWI_MODE) startWifi();
  Serial.println(String("Box ") + BOX_ID + " ready");
}

void loop() {
  if (wifiOn) { dns.processNextRequest(); server.handleClient(); }
  readMesh();
  readButtons();
  readWater();
  digitalWrite(PIN_LED_GREEN, millis() < greenUntil ? HIGH : LOW);
  if (wifiOn && !WIFI_ALWAYS_ON && (int32_t)(millis() - wifiUntil) > 0) stopWifi();
}
