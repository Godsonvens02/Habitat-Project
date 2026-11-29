/*
  SOS bio-powered bracelet - Wokwi simulation (Habitat Project, Group 4)
  ----------------------------------------------------------------------
  What the real bracelet does, reproduced with parts Wokwi can simulate:
    - SOS button        : short press = "I need help", long press (>1.5 s) = "I'm safe"
    - red / green LED   : red = sending / not confirmed, green = a box relayed the message
    - potentiometer     : stands for the supercapacitor voltage (charged by skin heat)
    - slide switch      : "a mesh box is in range" (ON) or not (OFF)
    - OLED              : shows what the bracelet is doing (the real one has no screen)
  LIVE LINK: Wokwi does not simulate LoRa radio. So in this demo the ESP32 joins Wokwi's
  virtual Wi-Fi ("Wokwi-GUEST") and sends the SOS to the same public MQTT relay as the
  jury's phone page. The online network simulator receives it, sends it from box to box,
  and answers on <room>/status:
     stage 2 = a box near the bracelet repeated it  -> LED green (the real implicit ack)
     stage 3 = it reached the rescue post           -> screen "At the post"
  The relay over the internet stands in for the radio wave. If there is no internet,
  the bracelet falls back to the offline demo (relay simulated from the slide switch).
  The real bracelet uses an ultra-low-power LoRa module; Wokwi uses an ESP32 to run the logic.

  Energy model (same numbers as the project document, approximate):
    supercap C = 1 F, usable between 3.3 V and 2.0 V : E = 1/2 C (V^2 - 2.0^2)
    one SOS = LoRa packet (~0.05 J) + 2 s listening for the relay (~0.03 J) = ~0.08 J
    skin heat harvesting ~10-100 uW refills about one SOS every 15-130 min
*/
#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define PIN_BTN    4     // SOS button to GND (internal pull-up)
#define PIN_RED    25
#define PIN_GREEN  26
#define PIN_RANGE  27    // slide switch: LOW = a box is in range
#define PIN_VCAP   34    // potentiometer = supercap voltage (0..3.3 V)

#define CAP_F        1.0f
#define V_MIN        2.0f
#define SOS_COST_J   0.08f
#define HARVEST_UW   40.0f
#define BRACELET_ID  12

// ---- live link (must match live/link.js in the GitHub repo)
#define ROOM          "habitat-g4-vqnqpcs0aa"
#define BRACELET_BOX  "B13"   // box closest to the person wearing the bracelet (flooded street)
#define RELAY_WAIT_MS 9000    // internet adds 1-3 s, so we wait longer than the real 2 s
#define POST_WAIT_MS  25000
const char *BROKERS[] = {"broker.hivemq.com", "broker.emqx.io"};
WiFiClient net;
PubSubClient mqtt(net);
int brokerIdx = 0;
uint32_t lastMqttTry = 0;
char liveMid[16] = "";
volatile int liveStage = 0;      // last stage received for liveMid: 0 none, 2 relayed, 3 at post, -1 lost
int liveHops = 0;
char liveDelay[8] = "";
bool liveSent = false;           // the current SOS went through the internet link

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

enum State { SLEEPING, SENDING, LISTENING, CONFIRMED, NOT_CONFIRMED, LOW_ENERGY };
bool atPost = false;
State state = SLEEPING;
uint32_t stateSince = 0, pressStart = 0, relayAt = 0;
bool pressed = false, helpMsg = true;
uint16_t packetId = 1;
float usedJ = 0;                 // energy spent since the last pot change (the pot sets the starting charge)
float lastPotV = -1;

float readCapV() {
  float v = analogRead(PIN_VCAP) * 3.3f / 4095.0f;
  if (fabs(v - lastPotV) > 0.05f) { lastPotV = v; usedJ = 0; }   // user turned the knob: new charge level
  float e = 0.5f * CAP_F * (v * v) - usedJ;
  if (e < 0) e = 0;
  return sqrtf(2.0f * e / CAP_F);                                 // voltage after the energy already used
}
float usableJ(float v) { return v <= V_MIN ? 0 : 0.5f * CAP_F * (v * v - V_MIN * V_MIN); }
int sosLeft(float v) { return (int)(usableJ(v) / SOS_COST_J); }

void setState(State s) { state = s; stateSince = millis(); }

void screen(const char *l1, const char *l2, const char *l3 = "") {
  float v = readCapV();
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1); oled.setCursor(0, 0);
  oled.printf("Bracelet #%d  %.2f V", BRACELET_ID, v);
  oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);
  oled.setTextSize(2); oled.setCursor(0, 16); oled.print(l1);
  oled.setTextSize(1); oled.setCursor(0, 38); oled.print(l2);
  oled.setCursor(0, 50); oled.print(l3);
  oled.display();
}

void printPacket(bool help) {
  // simplified Meshtastic-style header; the real packet payload is AES-encrypted with the channel key
  char text[40];
  snprintf(text, sizeof text, "SOS|BR%d|%s|%u|bracelet", BRACELET_ID, help ? "HELP" : "SAFE", packetId);
  Serial.println();
  Serial.println("---- LoRa packet (what the bracelet would send) ----");
  Serial.printf("to      : 0xFFFFFFFF (broadcast to every box)\n");
  Serial.printf("from    : 0xB12A%04X (bracelet #%d)\n", BRACELET_ID, BRACELET_ID);
  Serial.printf("id      : %u\n", packetId);
  Serial.printf("hop lim : 4   (boxes may relay it 4 times)\n");
  Serial.printf("relay   : bracelet never relays (transmit-only)\n");
  Serial.printf("text    : %s\n", text);
  Serial.printf("energy  : %.3f J used, %d SOS left in the supercap\n", SOS_COST_J, sosLeft(readCapV()));
  Serial.println("---------------------------------------------------");
}

// ---------------------------------------------------------------- live link
bool online() { return WiFi.status() == WL_CONNECTED && mqtt.connected(); }

// tiny JSON reader: enough for {"mid":"..","stage":3,"hops":4,"delay":"1.6"}
bool jsonStr(const char *js, const char *key, char *out, size_t n) {
  char k[16]; snprintf(k, sizeof k, "\"%s\":", key);
  const char *p = strstr(js, k); if (!p) return false;
  p += strlen(k); while (*p == ' ') p++;
  bool q = (*p == '"'); if (q) p++;
  size_t i = 0;
  while (*p && i + 1 < n && (q ? *p != '"' : (*p != ',' && *p != '}'))) out[i++] = *p++;
  out[i] = 0; return true;
}

void onMqtt(char *topic, byte *payload, unsigned int len) {
  char js[200]; len = len < sizeof js - 1 ? len : sizeof js - 1;
  memcpy(js, payload, len); js[len] = 0;
  char mid[16], v[8];
  if (!jsonStr(js, "mid", mid, sizeof mid) || strcmp(mid, liveMid) != 0) return;   // not our SOS
  if (!jsonStr(js, "stage", v, sizeof v)) return;
  int st = atoi(v);
  if (jsonStr(js, "hops", v, sizeof v)) liveHops = atoi(v);
  jsonStr(js, "delay", liveDelay, sizeof liveDelay);
  if (st > liveStage || st < 0) liveStage = st;
  Serial.printf("[live] simulator says: stage %d%s\n", st,
    st == 2 ? " (a box repeated our SOS)" : st == 3 ? " (arrived at the rescue post)" : st < 0 ? " (lost)" : "");
}

void wifiStart() {
  Serial.print("Wi-Fi Wokwi-GUEST");
  screen("Wi-Fi...", "Wokwi-GUEST", "for the live demo");
  WiFi.mode(WIFI_STA);
  WiFi.begin("Wokwi-GUEST", "", 6);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) { delay(250); Serial.print("."); }
  Serial.println(WiFi.status() == WL_CONNECTED ? " connected" : " not available: offline demo");
}

void mqttKeepAlive() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected()) { mqtt.loop(); return; }
  if (millis() - lastMqttTry < 5000 && lastMqttTry) return;   // retry every 5 s, never block the button for long
  lastMqttTry = millis();
  const char *host = BROKERS[brokerIdx];
  mqtt.setServer(host, 1883);
  char cid[24]; snprintf(cid, sizeof cid, "bracelet-%08lx", (unsigned long)esp_random());
  Serial.printf("[live] relay %s ... ", host);
  if (mqtt.connect(cid)) {
    mqtt.subscribe(ROOM "/status");
    Serial.println("connected, listening for the simulator");
  } else {
    Serial.printf("failed (%d)\n", mqtt.state());
    brokerIdx = (brokerIdx + 1) % 2;   // try the other public relay next time
  }
}

// returns true if the SOS left through the internet link
bool livePublish(bool help) {
  if (!online()) return false;
  snprintf(liveMid, sizeof liveMid, "br%04lx-%u", (unsigned long)(esp_random() & 0xFFFF), packetId);
  liveStage = 0; liveHops = 0; liveDelay[0] = 0;
  char js[160];
  snprintf(js, sizeof js,
    "{\"mid\":\"%s\",\"box\":\"%s\",\"type\":\"%s\",\"source\":\"bracelet\",\"people\":1,\"ts\":%lu}",
    liveMid, BRACELET_BOX, help ? "HELP" : "SAFE", (unsigned long)millis());
  bool ok = mqtt.publish(ROOM "/sos", js);
  Serial.printf("[live] %s -> %s/sos : %s\n", ok ? "sent" : "NOT sent", ROOM, js);
  return ok;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);
  pinMode(PIN_RANGE, INPUT_PULLUP);
  pinMode(PIN_RED, OUTPUT); pinMode(PIN_GREEN, OUTPUT);
  Wire.begin(21, 22);
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  mqtt.setCallback(onMqtt);
  mqtt.setBufferSize(512);
  mqtt.setSocketTimeout(5);
  wifiStart();
  mqttKeepAlive();
  Serial.println("Bracelet ready. Short press = SOS, long press = I'm safe.");
  Serial.printf("Harvesting about %.0f uW: +1 SOS every %.0f min.\n", HARVEST_UW, SOS_COST_J / (HARVEST_UW * 1e-6f) / 60.0f);
}

void loop() {
  mqttKeepAlive();
  uint32_t now = millis();
  bool down = digitalRead(PIN_BTN) == LOW;

  // ---- button: short or long press, only while sleeping
  if (down && !pressed) { pressed = true; pressStart = now; }
  if (!down && pressed) {
    pressed = false;
    if (state == SLEEPING || state == CONFIRMED || state == NOT_CONFIRMED) {
      helpMsg = (now - pressStart) < 1500;
      if (sosLeft(readCapV()) < 1) { setState(LOW_ENERGY); Serial.println("Supercap too low for one SOS"); }
      else {
        setState(SENDING); usedJ += SOS_COST_J; printPacket(helpMsg); atPost = false;
        // radio stand-in: only goes out if a box is in range (slide switch ON)
        liveSent = digitalRead(PIN_RANGE) == LOW && livePublish(helpMsg);
        packetId++;
      }
    }
  }

  // ---- state machine
  switch (state) {
    case SLEEPING: {
      digitalWrite(PIN_RED, LOW); digitalWrite(PIN_GREEN, LOW);
      char l2[24]; snprintf(l2, sizeof l2, "%d SOS in reserve", sosLeft(readCapV()));
      screen("Asleep", l2, pressed && now - pressStart > 1500 ? "release: I'm safe" : (online() ? "press = SOS  [live]" : "press = SOS  [offline]"));
      delay(30);   // real bracelet: deep sleep here, wakes on the button
      break;
    }
    case SENDING:
      digitalWrite(PIN_RED, HIGH);
      screen(helpMsg ? "SOS..." : "SAFE...", "LoRa packet sent", "listening 2 s");
      if (now - stateSince > 400) {
        setState(LISTENING);
        relayAt = (!liveSent && digitalRead(PIN_RANGE) == LOW) ? now + random(400, 1300) : 0;
        if (liveSent) Serial.println("Listening... waiting for the network simulator");
        else Serial.println(relayAt ? "Listening... a box is in range (offline demo)" : "Listening... no box in range");
      }
      break;
    case LISTENING:
      digitalWrite(PIN_RED, (now / 150) % 2);
      screen("Listening", "for a box relay", liveSent ? "via live simulator" : "");
      if (liveSent && liveStage >= 2) {
        setState(CONFIRMED); atPost = liveStage >= 3;
        Serial.println("Relay heard: a box repeated our message -> LED green");
      } else if (liveSent && (liveStage < 0 || now - stateSince > RELAY_WAIT_MS)) {
        setState(NOT_CONFIRMED);
        Serial.println("No relay heard -> LED red, press again or walk to a box");
      } else if (liveSent) {
        // keep listening
      } else if (relayAt && now >= relayAt) {
        setState(CONFIRMED);
        Serial.println("Relay heard: a box repeated our message -> LED green");
      } else if (now - stateSince > 2000) {
        setState(NOT_CONFIRMED);
        Serial.println("No relay heard in 2 s -> LED red, press again or walk to a box");
      }
      break;
    case CONFIRMED:
      digitalWrite(PIN_RED, LOW); digitalWrite(PIN_GREEN, HIGH);
      if (liveSent && liveStage >= 3 && !atPost) {
        atPost = true; stateSince = now;
        Serial.printf("At the rescue post: %d hops, %s s\n", liveHops, liveDelay);
      }
      if (atPost && liveSent) {
        char l3[24]; snprintf(l3, sizeof l3, "%d hops, %s s", liveHops, liveDelay);
        screen("At post", helpMsg ? "help is coming" : "you are safe", l3);
      } else {
        screen(helpMsg ? "Relayed" : "Noted", helpMsg ? "help is coming" : "you are safe", liveSent ? "going to the post" : "");
      }
      if (now - stateSince > (liveSent && !atPost ? POST_WAIT_MS : 6000)) setState(SLEEPING);
      break;
    case NOT_CONFIRMED:
      digitalWrite(PIN_GREEN, LOW); digitalWrite(PIN_RED, (now / 500) % 2);
      screen("No relay", "press again", "or go to a box");
      if (now - stateSince > 6000) setState(SLEEPING);
      break;
    case LOW_ENERGY:
      digitalWrite(PIN_RED, (now / 120) % 2);
      screen("Low", "not enough energy", "wear it, or use box");
      if (now - stateSince > 2500) setState(SLEEPING);
      break;
  }
  delay(15);
}
