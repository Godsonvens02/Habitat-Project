/*
  SOS bio-powered bracelet - Wokwi simulation (Habitat Project, Group 4)
  ----------------------------------------------------------------------
  What the real bracelet does, reproduced with parts Wokwi can simulate:
    - SOS button        : short press = "I need help", long press (>1.5 s) = "I'm safe"
    - red / green LED   : red = sending / not confirmed, green = a box relayed the message
    - potentiometer     : stands for the supercapacitor voltage (charged by skin heat)
    - slide switch      : "a mesh box is in range" (ON) or not (OFF)
    - OLED              : shows what the bracelet is doing (the real one has no screen)
  Wokwi does not simulate LoRa radio, so the packet the bracelet would send is printed
  on the serial monitor, and the "relay heard" is simulated from the slide switch.
  The real bracelet uses an ultra-low-power LoRa module; Wokwi uses an ESP32 to run the logic.

  Energy model (same numbers as the project document, approximate):
    supercap C = 1 F, usable between 3.3 V and 2.0 V : E = 1/2 C (V^2 - 2.0^2)
    one SOS = LoRa packet (~0.05 J) + 2 s listening for the relay (~0.03 J) = ~0.08 J
    skin heat harvesting ~10-100 uW refills about one SOS every 15-130 min
*/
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

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

enum State { SLEEPING, SENDING, LISTENING, CONFIRMED, NOT_CONFIRMED, LOW_ENERGY };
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

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);
  pinMode(PIN_RANGE, INPUT_PULLUP);
  pinMode(PIN_RED, OUTPUT); pinMode(PIN_GREEN, OUTPUT);
  Wire.begin(21, 22);
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  Serial.println("Bracelet ready. Short press = SOS, long press = I'm safe.");
  Serial.printf("Harvesting about %.0f uW: +1 SOS every %.0f min.\n", HARVEST_UW, SOS_COST_J / (HARVEST_UW * 1e-6f) / 60.0f);
}

void loop() {
  uint32_t now = millis();
  bool down = digitalRead(PIN_BTN) == LOW;

  // ---- button: short or long press, only while sleeping
  if (down && !pressed) { pressed = true; pressStart = now; }
  if (!down && pressed) {
    pressed = false;
    if (state == SLEEPING || state == CONFIRMED || state == NOT_CONFIRMED) {
      helpMsg = (now - pressStart) < 1500;
      if (sosLeft(readCapV()) < 1) { setState(LOW_ENERGY); Serial.println("Supercap too low for one SOS"); }
      else { setState(SENDING); usedJ += SOS_COST_J; printPacket(helpMsg); packetId++; }
    }
  }

  // ---- state machine
  switch (state) {
    case SLEEPING: {
      digitalWrite(PIN_RED, LOW); digitalWrite(PIN_GREEN, LOW);
      char l2[24]; snprintf(l2, sizeof l2, "%d SOS in reserve", sosLeft(readCapV()));
      screen("Asleep", l2, pressed && now - pressStart > 1500 ? "release: I'm safe" : "press = SOS");
      delay(30);   // real bracelet: deep sleep here, wakes on the button
      break;
    }
    case SENDING:
      digitalWrite(PIN_RED, HIGH);
      screen(helpMsg ? "SOS..." : "SAFE...", "LoRa packet sent", "listening 2 s");
      if (now - stateSince > 400) {
        setState(LISTENING);
        relayAt = digitalRead(PIN_RANGE) == LOW ? now + random(400, 1300) : 0;
        Serial.println(relayAt ? "Listening... a box is in range" : "Listening... no box in range");
      }
      break;
    case LISTENING:
      digitalWrite(PIN_RED, (now / 150) % 2);
      screen("Listening", "for a box relay", "");
      if (relayAt && now >= relayAt) {
        setState(CONFIRMED);
        Serial.println("Relay heard: a box repeated our message -> LED green");
      } else if (now - stateSince > 2000) {
        setState(NOT_CONFIRMED);
        Serial.println("No relay heard in 2 s -> LED red, press again or walk to a box");
      }
      break;
    case CONFIRMED:
      digitalWrite(PIN_RED, LOW); digitalWrite(PIN_GREEN, HIGH);
      screen(helpMsg ? "Relayed" : "Noted", helpMsg ? "help is coming" : "you are safe", "");
      if (now - stateSince > 5000) setState(SLEEPING);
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
