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
<!DOCTYPE html>
<html lang="fr">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>SOS-WiFi</title>
<style>
/* VOICE calm, clear, for people under stress. IDEA an emergency card. PICTURE the two big buttons.
   COLOUR white, red for help, green for safe, one blue for status. TYPE system font, large. LAYOUT one column. */
:root{color-scheme:light dark;--bg:light-dark(#ffffff,#111418);--ink:light-dark(#14181d,#f2f4f6);--muted:light-dark(#5b6670,#a9b3bc);
--line:light-dark(#dfe4e8,#2b323a);--red:#d63c3c;--green:#23924a;--blue:#2f6db5;--soft:light-dark(#f3f6f9,#1b2026)}
:root[data-theme=light]{color-scheme:light}:root[data-theme=dark]{color-scheme:dark}
*{box-sizing:border-box;min-width:0}
body{margin:0;background:var(--bg);color:var(--ink);font:18px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,Arial,sans-serif}
.wrap{max-width:460px;margin:0 auto;padding:16px 18px 28px}
.top{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-bottom:6px}
.badge{font-size:14px;color:var(--muted)}
.badge b{color:var(--ink)}
.lang{display:flex;border:1px solid var(--line);border-radius:10px;overflow:hidden}
.lang button{border:0;background:none;color:var(--ink);font:600 15px system-ui;padding:8px 12px;min-height:40px}
.lang button.on{background:var(--blue);color:#fff}
h1{font-size:30px;line-height:1.1;margin:14px 0 6px}
p.lead{margin:0 0 18px;color:var(--muted)}
.big{display:block;width:100%;border:0;border-radius:18px;color:#fff;font:700 28px/1.1 system-ui;padding:30px 18px;margin:0 0 14px;cursor:pointer;text-align:left}
.big small{display:block;font:500 16px/1.3 system-ui;opacity:.92;margin-top:6px}
.help{background:var(--red)}.safe{background:var(--green)}
.big:focus-visible,.btn:focus-visible,.chip:focus-visible{outline:3px solid var(--blue);outline-offset:3px}
.note{font-size:14px;color:var(--muted);margin-top:8px}
.card{background:var(--soft);border-radius:16px;padding:16px;margin:12px 0}
.row{display:flex;align-items:center;justify-content:space-between;gap:12px}
.step{display:flex;align-items:center;gap:10px}
.step button{width:56px;height:56px;border-radius:14px;border:1px solid var(--line);background:var(--bg);color:var(--ink);font:700 28px system-ui}
.count{font:700 32px system-ui;min-width:44px;text-align:center}
.chips{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}
.chip{border:1px solid var(--line);background:var(--bg);color:var(--ink);border-radius:999px;padding:10px 14px;font:500 16px system-ui;min-height:44px}
.chip.on{background:var(--ink);color:var(--bg);border-color:var(--ink)}
textarea{width:100%;font:16px system-ui;border:1px solid var(--line);border-radius:12px;padding:12px;background:var(--bg);color:var(--ink);resize:none}
.btn{display:block;width:100%;border:0;border-radius:14px;padding:18px;font:700 22px system-ui;cursor:pointer;margin-top:14px;background:var(--red);color:#fff}
.btn.ghost{background:none;color:var(--ink);border:1px solid var(--line);font-weight:600;font-size:18px}
.tl{list-style:none;margin:8px 0 0;padding:0}
.tl li{display:flex;gap:12px;align-items:center;padding:9px 0;color:var(--muted)}
.tl li i{width:26px;height:26px;border-radius:50%;border:2px solid var(--line);flex:none;display:grid;place-items:center;font-style:normal;font-size:15px;color:#fff}
.tl li.done{color:var(--ink)}
.tl li.done i{background:var(--green);border-color:var(--green)}
.tl li.now i{border-color:var(--blue);animation:p 1s infinite alternate}
@keyframes p{to{background:var(--blue)}}
@media (prefers-reduced-motion:reduce){.tl li.now i{animation:none;background:var(--blue)}}
.ok{font:700 26px/1.15 system-ui;margin:4px 0 8px}
.tips{margin:6px 0 0;padding-left:20px}
.tips li{margin:4px 0}
.demo{margin-top:22px;font-size:13px;color:var(--muted);text-align:center}
[hidden]{display:none!important}
</style>
</head>
<body>
<div class="wrap">
  <div class="top">
    <div class="badge"><span data-t="box">Boîtier</span> <b id="boxId">B6</b> · <span data-t="noNet">sans internet</span></div>
    <div class="lang"><button data-l="fr" class="on">FR</button><button data-l="en">EN</button></div>
  </div>

  <!-- screen 1: choose -->
  <section id="s1">
    <h1 data-t="q">Comment allez-vous&nbsp;?</h1>
    <p class="lead" data-t="lead">Votre message part par radio jusqu'au poste de secours du Couvent.</p>
    <button class="big help" id="bHelp"><span data-t="help">J'ai besoin d'aide</span><small data-t="helpS">Les secours voient votre boîtier</small></button>
    <button class="big safe" id="bSafe"><span data-t="safe">Je vais bien</span><small data-t="safeS">Rassurez vos voisins et les bénévoles</small></button>
    <p class="note" data-t="foot">Pas de réseau, pas d'appli : cette page vient du boîtier le plus proche.</p>
  </section>

  <!-- screen 2: details for help -->
  <section id="s2" hidden>
    <h1 data-t="q2">Combien de personnes&nbsp;?</h1>
    <div class="card row">
      <span data-t="people">Personnes avec vous</span>
      <div class="step"><button id="minus" aria-label="-">−</button><span class="count" id="n">1</span><button id="plus" aria-label="+">+</button></div>
    </div>
    <div class="card">
      <div data-t="needs">Besoin particulier (facultatif)</div>
      <div class="chips" id="chips">
        <button class="chip" data-k="injured" data-t="injured">Blessé</button>
        <button class="chip" data-k="elderly" data-t="elderly">Personne âgée</button>
        <button class="chip" data-k="child" data-t="child">Enfant</button>
        <button class="chip" data-k="medical" data-t="medical">Médicament / soin</button>
        <button class="chip" data-k="pet" data-t="pet">Animal</button>
      </div>
      <div style="margin-top:12px"><textarea id="txt" rows="2" maxlength="80" data-ph="ph"></textarea></div>
    </div>
    <button class="btn" id="send" data-t="send">Envoyer l'appel à l'aide</button>
    <button class="btn ghost" id="back" data-t="back">Retour</button>
  </section>

  <!-- screen 3: status -->
  <section id="s3" hidden>
    <div class="ok" id="okTitle"></div>
    <div class="card">
      <ul class="tl" id="tl">
        <li id="t1"><i>✓</i><span data-t="st1">Reçu par le boîtier</span></li>
        <li id="t2"><i>✓</i><span data-t="st2">Relayé de boîtier en boîtier</span></li>
        <li id="t3"><i>✓</i><span data-t="st3">Arrivé au poste de secours</span></li>
      </ul>
    </div>
    <div class="card" id="tipsCard">
      <b data-t="whileW">En attendant</b>
      <ul class="tips"><li data-t="tip1">Montez à l'étage, loin de l'eau.</li><li data-t="tip2">Coupez l'électricité si l'eau entre.</li><li data-t="tip3">Restez visible depuis une fenêtre.</li></ul>
    </div>
    <button class="btn ghost" id="again" data-t="again">Envoyer un autre message</button>
  </section>

  <p class="demo" id="demo" hidden data-t="demo">Démo : sans boîtier réel, l'envoi et la confirmation sont simulés.</p>
</div>
<script>
{
const T={fr:{box:"Boîtier",noNet:"sans internet",q:"Comment allez-vous ?",lead:"Votre message part par radio jusqu'au poste de secours du Couvent.",
help:"J'ai besoin d'aide",helpS:"Les secours voient votre boîtier",safe:"Je vais bien",safeS:"Rassurez vos voisins et les bénévoles",
foot:"Pas de réseau, pas d'appli : cette page vient du boîtier le plus proche.",q2:"Combien de personnes ?",people:"Personnes avec vous",
needs:"Besoin particulier (facultatif)",injured:"Blessé",elderly:"Personne âgée",child:"Enfant",medical:"Médicament / soin",pet:"Animal",
ph:"Un mot pour les secours (étage, porte…)",send:"Envoyer l'appel à l'aide",back:"Retour",st1:"Reçu par le boîtier",st2:"Relayé de boîtier en boîtier",
st3:"Arrivé au poste de secours",whileW:"En attendant",tip1:"Montez à l'étage, loin de l'eau.",tip2:"Coupez l'électricité si l'eau entre.",
tip3:"Restez visible depuis une fenêtre.",again:"Envoyer un autre message",okHelp:"Appel envoyé. L'aide arrive.",okSafe:"Merci, c'est noté : vous allez bien.",
sending:"Envoi en cours…",fail:"Pas encore de confirmation. Réessayez, ou appuyez sur le bouton rouge du boîtier.",
demo:"Démo : sans boîtier réel, l'envoi et la confirmation sont simulés.",wait:"Patientez 30 s avant un nouvel envoi."},
en:{box:"Box",noNet:"no internet",q:"How are you?",lead:"Your message travels by radio to the rescue post at the Couvent.",
help:"I need help",helpS:"Rescuers see which box you are near",safe:"I'm safe",safeS:"Reassure your neighbours and volunteers",
foot:"No network, no app: this page comes from the nearest box.",q2:"How many people?",people:"People with you",
needs:"Special need (optional)",injured:"Injured",elderly:"Elderly person",child:"Child",medical:"Medicine / care",pet:"Pet",
ph:"A word for rescuers (floor, door…)",send:"Send the call for help",back:"Back",st1:"Received by the box",st2:"Relayed box to box",
st3:"Reached the rescue post",whileW:"While you wait",tip1:"Go upstairs, away from the water.",tip2:"Switch off the power if water comes in.",
tip3:"Stay visible from a window.",again:"Send another message",okHelp:"Call sent. Help is coming.",okSafe:"Thank you, noted: you are safe.",
sending:"Sending…",fail:"No confirmation yet. Try again, or press the red button on the box.",
demo:"Demo: with no real box, sending and confirmation are simulated.",wait:"Please wait 30 s before sending again."}};
let L="fr",n=1,kind="",msgId=null,poll=null,demo=false;const needs=new Set();
const $=id=>document.getElementById(id);
const tr=k=>T[L][k]||k;
function lang(l){L=l;document.documentElement.lang=l;
  document.querySelectorAll("[data-t]").forEach(e=>e.textContent=tr(e.dataset.t));
  document.querySelectorAll("[data-ph]").forEach(e=>e.placeholder=tr(e.dataset.ph));
  document.querySelectorAll(".lang button").forEach(b=>b.classList.toggle("on",b.dataset.l===l));
  if(!$("s3").hidden)$("okTitle").textContent=tr(kind==="SAFE"?"okSafe":"okHelp");}
function show(id){["s1","s2","s3"].forEach(s=>$(s).hidden=s!==id);window.scrollTo(0,0);}
function stage(k){["t1","t2","t3"].forEach((id,i)=>{const li=$(id);li.classList.toggle("done",i<k);li.classList.toggle("now",i===k);});}
async function send(type){
  kind=type;const body=new URLSearchParams({type,people:type==="HELP"?n:0,needs:[...needs].join(","),note:$("txt").value.slice(0,80)});
  show("s3");$("okTitle").textContent=tr("sending");$("tipsCard").hidden=type!=="HELP";stage(0);
  try{const r=await fetch("/sos",{method:"POST",body});if(r.status===429){$("okTitle").textContent=tr("wait");return;}
      if(!r.ok)throw 0;const j=await r.json();msgId=j.id;$("boxId").textContent=j.box||$("boxId").textContent;}
  catch(e){demo=true;$("demo").hidden=false;msgId="demo";}
  stage(1);$("okTitle").textContent=tr(type==="SAFE"?"okSafe":"okHelp");
  if(demo){setTimeout(()=>stage(2),1400);setTimeout(()=>stage(3),3200);return;}
  let tries=0;clearInterval(poll);
  poll=setInterval(async()=>{tries++;
    try{const r=await fetch("/status?id="+encodeURIComponent(msgId));const j=await r.json();stage(j.stage);if(j.stage>=3)clearInterval(poll);}catch(e){}
    if(tries>40){clearInterval(poll);$("okTitle").textContent=tr("fail");}},1500);
}
$("bHelp").onclick=()=>{n=1;$("n").textContent=n;needs.clear();document.querySelectorAll(".chip").forEach(c=>c.classList.remove("on"));$("txt").value="";show("s2");};
$("bSafe").onclick=()=>send("SAFE");
$("minus").onclick=()=>{n=Math.max(1,n-1);$("n").textContent=n;};
$("plus").onclick=()=>{n=Math.min(20,n+1);$("n").textContent=n;};
document.querySelectorAll(".chip").forEach(c=>c.onclick=()=>{const k=c.dataset.k;needs.has(k)?needs.delete(k):needs.add(k);c.classList.toggle("on");});
$("send").onclick=()=>send("HELP");
$("back").onclick=()=>show("s1");
$("again").onclick=()=>{clearInterval(poll);show("s1");};
document.querySelectorAll(".lang button").forEach(b=>b.onclick=()=>lang(b.dataset.l));
lang((navigator.language||"fr").startsWith("fr")?"fr":"en");
}
</script>
</body>
</html>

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
