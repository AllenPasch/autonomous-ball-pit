// Direct builds own the motor UART. Assisted builds relay phone input to the Pi over USB.
#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <DNSServer.h>
#include <Update.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <WiFi.h>
#include <driver/uart.h>
#include <hal/uart_ll.h>
#include <inttypes.h>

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
#ifndef ASSISTED_USB
static DriveGate gate;
static WheelWriter writer;
static uart_dev_t *const wheelUart = UART_LL_GET_HW(UART_NUM_2);
static uint32_t lastRxPoll;
static portMUX_TYPE txLock = portMUX_INITIALIZER_UNLOCKED;
static hover::FeedbackParser parser;
static WheelFeedback feedback;
#endif
static int driver = -1;  // allowed driver: WebSocket client number or ble::CLIENT_ID
static uint8_t maxPct = DEFAULT_MAX_PCT;
static Effect effect = Effect::Rainbow;
static Adafruit_NeoPixel strip(LED_LAYOUT.total(), LED_PIN, NEO_GRB + NEO_KHZ800);
#ifndef ASSISTED_USB
static bool freewheel = false;  // UART silence lets the wheel board release speed control after standstill.
static uint32_t freewheelRequestedAt = 0;
#endif
static bool updating = false;
static uint32_t lastStatusMs = 0, lastLedMs = 0, noteMs = 0;
static const char *note = "";

#ifndef ASSISTED_USB
static void setNote(const char *n) {
  note = n;
  noteMs = millis();
}

static bool idleFor(uint32_t ms) {
  return gate.current().isZero() && writer.out == Motion{0, 0} && feedback.stillFor(millis(), ms);
}

// A single RX FIFO with no background reader. Bytes in this snapshot arrived
// after the previous snapshot began. Dating valid frames at that lower bound
// prevents a delayed loop from turning an old buffer into fresh feedback.
static void pollFeedback() {
  const uint32_t now = millis();
  gate.poll(now);
  uint8_t bytes[UART_LL_FIFO_DEF_LEN];
  unsigned n = uart_ll_get_rxfifo_len(wheelUart);
  uart_ll_read_rxfifo(wheelUart, bytes, n);
  constexpr uint32_t rxErrors = UART_INTR_RXFIFO_OVF | UART_INTR_FRAM_ERR | UART_INTR_PARITY_ERR;
  if (uart_ll_get_intraw_mask(wheelUart) & rxErrors) {
    uart_ll_rxfifo_rst(wheelUart);
    uart_ll_clr_intsts_mask(wheelUart, rxErrors);
    parser = {};
    feedback = {};
    gate.loseFeedback();
  } else {
    hover::Feedback frame;
    for (unsigned i = 0; i < n; ++i) {
      if (parser.feed(bytes[i], frame)) {
        feedback.observe(frame, lastRxPoll, now);
        gate.feedback(lastRxPoll, now);
      }
    }
  }
  lastRxPoll = now;
}

static void serviceWheels() {
  pollFeedback();
  uint8_t frame[hover::COMMAND_SIZE];
  portENTER_CRITICAL(&txLock);
  uint32_t now = millis();
  if (writer.next(now, uart_ll_is_tx_idle(wheelUart), gate, RAMP, LIMITS, maxPct, frame)) {
    uart_ll_write_txfifo(wheelUart, frame, sizeof frame);
    if (!(writer.out == Motion{0, 0})) feedback.stillSince = now;
  }
  portEXIT_CRITICAL(&txLock);
}

static void setDriver(int num) {
  driver = num;
  gate.reset();
}

static void stopAll(bool hard = false) {
  gate.stop(millis(), hard);
  freewheel = false;
}

#else
#include "pi_relay.h"
#endif
// One handler for both links. `client`: WebSocket number or ble::CLIENT_ID.
static void onConnect(int client) {
#ifdef ASSISTED_USB
  confirm[client]=0;
#endif
  if (driver < 0 || driver == client) setDriver(client);
}

static void onDisconnect(int client) {
  if (client == driver) setDriver(-1);
}

static void handleMessage(int client, const char *msg) {
#ifndef ASSISTED_USB
  gate.poll(millis());
#else
  uint32_t number;
  if (!strncmp(msg,"confirm ",8) && wire::number(msg+8,number) && number) {
    confirm[client]=number;changed=true;return;
  }
#endif
  long val;
  ControlSample sample;
  if (strcmp(msg, "stop") == 0) {  // anyone may stop
    stopAll();
#ifndef ASSISTED_USB
    setNote("Stopped");
#endif
  } else if (strcmp(msg, "claim") == 0) {
    if (driver < 0) setDriver(client);
  } else if (client != driver || updating) {
    return;
  } else if (strcmp(msg, "hard-stop") == 0) {
    stopAll(true);
#ifndef ASSISTED_USB
    setNote("Hard stop");
#endif
  } else if (sscanf(msg, "fx %ld", &val) == 1) {
    if (val >= 0 && val < (long)Effect::Count) effect = (Effect)val;
  } else if (sscanf(msg, "max %ld", &val) == 1) {
    maxPct = val < MIN_MAX_PCT ? MIN_MAX_PCT : (val > 100 ? 100 : val);
#ifndef ASSISTED_USB
  } else if (sscanf(msg, "fw %ld", &val) == 1) {
    if (val && !freewheel) {
      if (idleFor(0)) {
        freewheel = true;
        freewheelRequestedAt = millis();
        gate.reset();
      } else {
        setNote(feedback.fresh(millis()) ? "Stand still first" : "Wheel feedback unavailable");
      }
    } else if (!val && freewheel) {
      freewheel = false;
      gate.reset();
    }
  } else if (!freewheel && parseControl(msg, sample)) {
    gate.onInput(sample, millis());
#else
    char line[12];
    snprintf(line,sizeof line,"max %u",maxPct);
    forward(line);
  } else if (!strcmp(msg,"fw 0") || !strcmp(msg,"fw 1") || parseControl(msg,sample)) {
    forward(msg);
#endif
  }
}

static void onWs(uint8_t num, WStype_t type, uint8_t *payload, size_t len) {
  if (type == WStype_CONNECTED) return onConnect(num);
  if (type == WStype_DISCONNECTED) return onDisconnect(num);
  if (type != WStype_TEXT) return;
  char msg[48];
  if (len >= sizeof msg || memchr(payload, 0, len)) return;
  memcpy(msg, payload, len);
  msg[len] = 0;
  handleMessage(num, msg);
}

static void pollBle() {
  ble::Event e;
  while (ble::next(e)) {
    if (e.kind == ble::Resync) {
      stopAll();
      onDisconnect(ble::CLIENT_ID);
      if (ble::connected) onConnect(ble::CLIENT_ID);
    } else if (e.kind == ble::Connect) onConnect(ble::CLIENT_ID);
    else if (e.kind == ble::Disconnect) onDisconnect(ble::CLIENT_ID);
    else handleMessage(ble::CLIENT_ID, e.text);
  }
}

#ifndef ASSISTED_USB
// One opaque ticket is shared by several fresh samples from the current driver.
static void statusFor(int client, uint32_t now, Drive d, uint64_t ticket, char *json, size_t size) {
  uint32_t age = now - feedback.sampledAt;
  long fbAge = feedback.received ? (long)min(age, (uint32_t)INT32_MAX) : -1;
  int fw = freewheel ? (feedback.releasedSince(freewheelRequestedAt, now) ? 2 : 1) : 0;
  char key[17] = "";
  if (client == driver && ticket) snprintf(key, sizeof key, "%016" PRIx64, ticket);
  snprintf(json, size,
           "{\"key\":\"%s\",\"me\":%d,\"drv\":%d,\"spd\":%d,\"str\":%d,\"arm\":%d,\"max\":%u,\"fw\":%d,\"fx\":%d,\"ms\":%lu,"
           "\"note\":\"%s\",\"fb\":%ld,\"bat\":%d,\"l\":%d,\"r\":%d,\"t\":%d}",
           key, client == driver, driver >= 0, d.speed, d.steer, gate.armed(), maxPct, fw, (int)effect, (unsigned long)now, note, fbAge, feedback.last.batVoltage, feedback.last.speedL, feedback.last.speedR, feedback.last.boardTemp);
}

#endif
static void pushStatus(uint32_t now, Drive d) {
#ifndef ASSISTED_USB
  if (*note && now - noteMs > 3000) note = "";
  uint64_t ticket = 0;
  if (driver >= 0 && !freewheel && !updating) {
    esp_fill_random(&ticket, sizeof ticket);
    if (!gate.issue(ticket, now)) ticket = 0;
  }
  char json[240];
#else
  char json[480];
  uint64_t ticket=0;
#endif
  for (uint8_t i = 0; i < WEBSOCKETS_SERVER_CLIENT_MAX; i++) {
    if (!ws.clientIsConnected(i)) continue;
    statusFor(i, now, d, ticket, json, sizeof json);
    ws.sendTXT(i, json);
  }
  if (ble::connected) {
    statusFor(ble::CLIENT_ID, now, d, ticket, json, sizeof json);
    ble::send(json);
  }
}

// ---------- firmware update page (password = OTA_PASSWORD, user "ballpit") ----------
static bool authorised() {
  if (http.authenticate("ballpit", OTA_PASSWORD)) return true;
  http.requestAuthentication();
  return false;
}

#ifndef ASSISTED_USB
static void setupUpdatePage() {
  http.on("/update", HTTP_GET, [] {
    if (authorised()) http.send_P(200, "text/html", UPDATE_PAGE);
  });
  http.on(
      "/update", HTTP_POST,
      [] {
        if (!authorised()) return;
        bool ok = updating && !Update.hasError();
        http.send(ok ? 200 : 500, "text/plain", ok ? "OK, restarting" :
                  "Update failed or refused. Starting an update requires two seconds of fresh stationary wheel feedback.");
        if (ok) {
          delay(300);
          ESP.restart();
        }
        updating = false;
      },
      [] {
        HTTPUpload &up = http.upload();
        if (up.status == UPLOAD_FILE_START) {
          updating = http.authenticate("ballpit", OTA_PASSWORD) && idleFor(IDLE_MS);
          if (!updating) return;
          stopAll();
          serviceWheels();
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

#else
#include "assisted_update.h"
#endif
void setup() {
  Serial.begin(115200);
#ifndef ASSISTED_USB
  uart_config_t config{};
  config.baud_rate = HOVER_BAUD;
  config.data_bits = UART_DATA_8_BITS;
  config.parity = UART_PARITY_DISABLE;
  config.stop_bits = UART_STOP_BITS_1;
  config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  config.source_clk = UART_SCLK_APB;
  ESP_ERROR_CHECK(uart_param_config(UART_NUM_2, &config));
  ESP_ERROR_CHECK(uart_set_pin(UART_NUM_2, HOVER_TX_PIN, HOVER_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
  uart_ll_rxfifo_rst(wheelUart);
  lastRxPoll = millis();

#endif
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  dns.start(53, "*", WiFi.softAPIP());  // captive portal: every name points here
#ifndef ASSISTED_USB
  Serial.printf("Hotspot %s, open http://%s/\n", AP_SSID, WiFi.softAPIP().toString().c_str());

#endif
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

#ifndef ASSISTED_USB
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([] {
    stopAll();
    updating = true;
    serviceWheels();
  });
  ArduinoOTA.onError([](ota_error_t) { updating = false; gate.reset(); });
  ArduinoOTA.begin();

#endif
  ble::begin("Ball Pit", BLE_PASSKEY);

  strip.begin();
  strip.setBrightness(LED_BRIGHTNESS);
  strip.show();
}

static void drawLights(uint32_t now, Drive d) {
#ifdef ASSISTED_USB
  bool freewheel=state.fw && state.age(now)>=0;
#endif
  LightState s = {d.speed, d.steer, freewheel, effect, now};
  for (uint16_t i = 0; i < strip.numPixels(); i++) {
    Rgb c = lights::pixel(i, LED_LAYOUT, s);
    strip.setPixelColor(i, c.r, c.g, c.b);
  }
  strip.show();
}

void loop() {
#ifndef ASSISTED_USB
  pollFeedback();
#else
  serviceRelay();
#endif
  dns.processNextRequest();
  ws.loop();
  http.handleClient();
  pollBle();

#ifndef ASSISTED_USB
  serviceWheels();
  uint32_t now = millis();
  Drive d = gate.current();
  if (now - lastStatusMs >= STATUS_MS) {
#else
  serviceRelay();
  uint32_t now=millis();
  Drive d{};
  if (state.age(now)>=0) d={(int8_t)(state.speed/10),(int8_t)(state.steer/10)};
  if (changed || now-lastStatusMs>=STATUS_MS) {
    changed=false;
#endif
    lastStatusMs = now;
    pushStatus(now, d);
  }
  if (now - lastLedMs >= LED_FRAME_MS) {
    lastLedMs = now;
    drawLights(now, d);
  }
#ifndef ASSISTED_USB
  if (idleFor(IDLE_MS)) ArduinoOTA.handle();
#else
  serviceUpdate();
#endif

}
