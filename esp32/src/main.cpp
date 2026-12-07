// Ball pit milestones 2-3: phone/laptop (Wi-Fi) or app (Wi-Fi/BLE) -> ESP32 -> UART -> hoverboard FOC firmware.
// No safety sensors yet. Safety here: hold-to-drive, input expiry, release-before-move, ramps,
// and the wheel firmware's own speed cap, ramp and serial timeout.
#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <DNSServer.h>
#include <Update.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <WiFi.h>

#include "config.h"
#include "drive_gate.h"
#include "hover_protocol.h"
#include "lights.h"
#include "motion.h"
#include "ble_link.h"
#include "web_pages.h"
#include "secrets.h"

static WebServer http(80);
static WebSocketsServer ws(81);
static DNSServer dns;
static DriveGate gate(INPUT_TIMEOUT_MS);
static hover::FeedbackParser parser;
static hover::Feedback feedback{};
static bool haveFeedback = false;
static uint32_t feedbackMs = 0;
static int driver = -1;  // allowed driver: WebSocket client number or ble::CLIENT_ID
static uint8_t maxPct = DEFAULT_MAX_PCT;
static Effect effect = Effect::Rainbow;
static Adafruit_NeoPixel strip(LED_LAYOUT.total(), LED_PIN, NEO_GRB + NEO_KHZ800);
static bool freewheel = false;  // no frames sent: wheel board times out to zero power
static bool updating = false;
static Motion out = {0, 0};  // ramped command actually sent
static uint32_t lastMotionMs = 0, lastSendMs = 0, lastStatusMs = 0, lastLedMs = 0, noteMs = 0;
static const char *note = "";

static void setNote(const char *n) {
  note = n;
  noteMs = millis();
}

static bool wheelsStill() {
  return canFreewheel(out, haveFeedback && millis() - feedbackMs < 500, feedback.speedL, feedback.speedR, STILL_RPM);
}

static bool idleFor(uint32_t ms) { return out == Motion{0, 0} && millis() - lastMotionMs >= ms && wheelsStill(); }

static void sendToBoard(Motion m) {
  uint8_t frame[hover::COMMAND_SIZE];
  hover::buildCommand(m.steer, m.speed, frame);
  Serial2.write(frame, sizeof frame);
}

static void setDriver(int num) {
  driver = num;
  gate.reset();
}

static void stopAll() {
  gate.reset();
  freewheel = false;  // STOP means hold still: motors back on, holding 0 rpm
}

// One handler for both links. `client`: WebSocket number or ble::CLIENT_ID.
static void onConnect(int client) {
  if (driver < 0) setDriver(client);
}

static void onDisconnect(int client) {
  if (client == driver) setDriver(-1);
}

static void handleMessage(int client, const char *msg) {
  unsigned long seq;
  long speed, steer, val;
  if (strcmp(msg, "stop") == 0) {  // anyone may stop
    stopAll();
    setNote("Stopped");
  } else if (strcmp(msg, "claim") == 0) {
    if (driver < 0) setDriver(client);
  } else if (client != driver || updating) {
    return;
  } else if (sscanf(msg, "fx %ld", &val) == 1) {
    if (val >= 0 && val < (long)Effect::Count) effect = (Effect)val;
  } else if (sscanf(msg, "max %ld", &val) == 1) {
    maxPct = val < MIN_MAX_PCT ? MIN_MAX_PCT : (val > 100 ? 100 : val);
  } else if (sscanf(msg, "fw %ld", &val) == 1) {
    if (val && !freewheel) {
      if (wheelsStill()) {
        freewheel = true;
        gate.reset();
        setNote("Freewheel on");
      } else {
        setNote("Stand still first");
      }
    } else if (!val && freewheel) {
      freewheel = false;
      gate.reset();
      setNote("Motors on");
    }
  } else if (!freewheel && sscanf(msg, "%lu %ld %ld", &seq, &speed, &steer) == 3) {
    gate.onInput({clampPct(speed), clampPct(steer)}, seq, millis());
  }
}

static void onWs(uint8_t num, WStype_t type, uint8_t *payload, size_t len) {
  if (type == WStype_CONNECTED) return onConnect(num);
  if (type == WStype_DISCONNECTED) return onDisconnect(num);
  if (type != WStype_TEXT) return;
  char msg[32];
  size_t n = len < sizeof msg - 1 ? len : sizeof msg - 1;
  memcpy(msg, payload, n);
  msg[n] = 0;
  handleMessage(num, msg);
}

static void pollBle() {
  ble::Event e;
  while (ble::next(e)) {
    if (e.text[0] == 1) onConnect(ble::CLIENT_ID);
    else if (e.text[0] == 2) onDisconnect(ble::CLIENT_ID);
    else handleMessage(ble::CLIENT_ID, e.text);
  }
}

// Status JSON, kept short for BLE notifications (< 200 bytes). "ms" lets the UI sync its edge glow with the strip.
static void statusFor(int client, uint32_t now, Drive d, char *json, size_t size) {
  long fbAge = haveFeedback ? (long)(now - feedbackMs) : -1;
  snprintf(json, size,
           "{\"me\":%d,\"drv\":%d,\"spd\":%d,\"str\":%d,\"arm\":%d,\"max\":%u,\"fw\":%d,\"fx\":%d,\"ms\":%lu,"
           "\"note\":\"%s\",\"fb\":%ld,\"bat\":%d,\"l\":%d,\"r\":%d,\"t\":%d}",
           client == driver, driver >= 0, d.speed, d.steer, gate.armed(), maxPct, freewheel, (int)effect, (unsigned long)now, note, fbAge, feedback.batVoltage, feedback.speedL, feedback.speedR, feedback.boardTemp);
}

static void pushStatus(uint32_t now, Drive d) {
  if (*note && now - noteMs > 3000) note = "";
  char json[220];
  for (uint8_t i = 0; i < WEBSOCKETS_SERVER_CLIENT_MAX; i++) {
    if (!ws.clientIsConnected(i)) continue;
    statusFor(i, now, d, json, sizeof json);
    ws.sendTXT(i, json);
  }
  if (ble::connected) {
    statusFor(ble::CLIENT_ID, now, d, json, sizeof json);
    ble::send(json);
  }
}

// ---------- firmware update page (password = OTA_PASSWORD, user "ballpit") ----------
static bool authorised() {
  if (http.authenticate("ballpit", OTA_PASSWORD)) return true;
  http.requestAuthentication();
  return false;
}

static void setupUpdatePage() {
  http.on("/update", HTTP_GET, [] {
    if (authorised()) http.send_P(200, "text/html", UPDATE_PAGE);
  });
  http.on(
      "/update", HTTP_POST,
      [] {
        if (!authorised()) return;
        bool ok = updating && !Update.hasError();
        http.send(ok ? 200 : 500, "text/plain", ok ? "OK, restarting" : "Update failed or refused (stand still first)");
        if (ok) {
          delay(300);
          ESP.restart();
        }
        updating = false;
      },
      [] {
        HTTPUpload &up = http.upload();
        if (up.status == UPLOAD_FILE_START) {
          updating = http.authenticate("ballpit", OTA_PASSWORD) && (freewheel || idleFor(IDLE_MS));
          if (!updating) return;
          stopAll();
          sendToBoard({0, 0});
          Update.begin(UPDATE_SIZE_UNKNOWN);
        } else if (!updating) {
          return;
        } else if (up.status == UPLOAD_FILE_WRITE) {
          Update.write(up.buf, up.currentSize);
        } else if (up.status == UPLOAD_FILE_END) {
          Update.end(true);
        } else if (up.status == UPLOAD_FILE_ABORTED) {
          Update.abort();
          updating = false;
        }
      });
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(HOVER_BAUD, SERIAL_8N1, HOVER_RX_PIN, HOVER_TX_PIN);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  dns.start(53, "*", WiFi.softAPIP());  // captive portal: every name points here
  Serial.printf("Hotspot %s, open http://%s/\n", AP_SSID, WiFi.softAPIP().toString().c_str());

  http.on("/", [] { http.send_P(200, "text/html", PAGE); });
  setupUpdatePage();
  http.onNotFound([] {  // phone connectivity checks land here and open the page
    http.sendHeader("Location", "http://192.168.4.1/", true);
    http.send(302, "text/plain", "");
  });
  http.begin();

  ws.begin();
  ws.onEvent(onWs);
  ws.enableHeartbeat(1000, 1000, 2);  // drop dead TCP links after ~3 s

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([] {
    stopAll();
    sendToBoard({0, 0});  // upload blocks the loop; the wheel board then times out as well
  });
  ArduinoOTA.begin();

  ble::begin("Ball Pit", BLE_PASSKEY);

  strip.begin();
  strip.setBrightness(LED_BRIGHTNESS);
  strip.show();
}

static void drawLights(uint32_t now, Drive d) {
  LightState s = {d.speed, d.steer, freewheel, effect, now};
  for (uint16_t i = 0; i < strip.numPixels(); i++) {
    Rgb c = lights::pixel(i, LED_LAYOUT, s);
    strip.setPixelColor(i, c.r, c.g, c.b);
  }
  strip.show();
}

void loop() {
  dns.processNextRequest();
  ws.loop();
  http.handleClient();
  pollBle();

  uint32_t now = millis();
  while (Serial2.available()) {
    if (parser.feed(Serial2.read(), feedback)) {
      haveFeedback = true;
      feedbackMs = now;
    }
  }

  if (freewheel || updating) gate.reset();
  Drive d = gate.current(now);

  if (now - lastSendMs >= HOVER_SEND_MS) {
    lastSendMs = now;
    out = RAMP.step(out, toMotion(d, LIMITS, maxPct));
    if (!(out == Motion{0, 0})) lastMotionMs = now;
    if (!freewheel) sendToBoard(out);
  }
  if (now - lastStatusMs >= STATUS_MS) {
    lastStatusMs = now;
    pushStatus(now, d);
  }
  if (now - lastLedMs >= LED_FRAME_MS) {
    lastLedMs = now;
    drawLights(now, d);
  }
  if (idleFor(IDLE_MS)) ArduinoOTA.handle();
}
