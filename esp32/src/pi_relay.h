#pragma once
#include "relay_state.h"
#include <memory>

// This profile has no motor UART. Only the Pi owns tickets and authority to drive.
static RelayState state;
static Grant grant;
static wire::Lines lines;
static uint32_t connection, session, sequence, outstanding, pollAt, lastPoll;
static uint32_t confirm[ble::CLIENT_ID + 1];
static int stopStatus; // 0 none, 1 requested, 2 inhibited, 3 unknown
static bool changed;
static String credential;
static std::unique_ptr<ArduinoOTAClass> receiver;
static bool closeReceiver;

static void resetRelay() {
  connection = sequence = outstanding = 0;
  state = RelayState{};
  changed = true;
  if (stopStatus)
    stopStatus = 3;
  memset(confirm, 0, sizeof confirm);
  grant = {};
  credential = "";
  closeReceiver = true;
}

static bool forward(const char *body) {
  if (!connection)
    return false;
  char line[wire::capacity];
  size_t n = wire::encode(line, "relay", connection, ++sequence, body);
  if (!n || Serial.availableForWrite() < int(n) || Serial.write((uint8_t *)line, n) != n) {
    resetRelay();
    return false;
  }
  return true;
}

static void setDriver(int num) {
  driver = num;
  session = num < 0 ? 0 : esp_random() | 1;
  char body[24];
  snprintf(body, sizeof body, "driver %lu", (unsigned long)session);
  state = RelayState{};
  outstanding = 0;
  forward(body);
}

static void stopAll(bool hard = false) {
  stopStatus = forward(hard ? "hard-stop" : "stop") ? 1 : 3;
  outstanding = 0;
  state = RelayState{};
  changed = true;
}

static void serviceRelay() {
  const uint32_t now = millis();
  if (grant.active)
    return;
  if (grant.expired(now))
    resetRelay();
  for (int n = Serial.available(); n > 0; n--) {
    wire::Record r;
    int result = lines.feed(Serial.read(), r);
    if (!result)
      continue;
    if (result < 0) {
      resetRelay();
      continue;
    }
    if (r.seq == 1 && r.is("relay", r.id, "hello", 0)) {
      resetRelay();
      connection = r.id;
      char body[36];
      snprintf(body, sizeof body, "ready %lu %u", (unsigned long)session, maxPct);
      forward(body);
      lastPoll = now;
    } else if (connection && r.id == connection) {
      if (grant.link && r.seq == grant.seq) {
        if (r.is("relay", connection, "denied", 0))
          grant = {};
        else if (!r.is("relay", connection, "granted", 0) || !grant.grant(connection, r.seq, now))
          resetRelay();
      } else if (outstanding && r.seq == outstanding && now - pollAt < STATUS_MS) {
        if (!state.read(r, connection, outstanding, session, pollAt)) {
          resetRelay();
          continue;
        }
        outstanding = 0;
        changed = true;
        if (stopStatus == 1 && !state.armed && !state.speed && !state.steer)
          stopStatus = 2;
        if (stopStatus == 2 && state.armed)
          stopStatus = 0;
      }
    }
  }
  if (connection && now - lastPoll >= STATUS_MS) {
    if (outstanding) {
      state = RelayState{};
      changed = true;
      if (stopStatus)
        stopStatus = 3;
      if (grant.granted) {
        resetRelay();
        return;
      }
    }
    lastPoll = pollAt = now;
    if (forward("poll"))
      outstanding = sequence;
  }
}

static void statusFor(int client, uint32_t now, Drive, uint64_t, char *json, size_t size) {
  int age = state.age(now);
  bool ok = age >= 0 && !grant.granted;
  uint32_t echo = confirm[client];
  confirm[client] = 0;
  int n = snprintf(json, size,
                   "{\"assist\":1,\"key\":\"\",\"ticket\":\"%s\",\"session\":%lu,\"me\":%d,\"drv\":%d,"
                   "\"spd\":%d,\"str\":%d,\"arm\":%d,\"max\":%u,\"fw\":%d,\"fx\":%d,\"ms\":%lu,"
                   "\"reason\":\"%s\",\"block\":%d,\"fb\":%d,\"bat\":%d,\"l\":%d,\"r\":%d,\"t\":%d,"
                   "\"confirm\":%lu,\"released\":%d,\"stop\":%d,\"rest\":%d}",
                   ok && client == driver ? state.ticket : "", (unsigned long)session, client == driver,
                   driver >= 0, ok ? state.speed / 10 : 0, ok ? state.steer / 10 : 0, ok && state.armed,
                   maxPct, state.fw != 0, (int)effect, (unsigned long)now, state.reason, ok ? state.mask : 15,
                   age, state.bat, state.left, state.right, state.temp, (unsigned long)echo,
                   ok && echo && state.fw == 2,
                   stopStatus == 1 ? 1
                   : ok            ? stopStatus
                                   : (stopStatus ? 3 : 0),
                   ok && state.rest);
  if (n < 0 || size_t(n) >= size)
    strcpy(json, "{\"assist\":1,\"block\":15,\"fb\":-1}");
}
