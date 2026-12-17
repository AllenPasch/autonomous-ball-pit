#include <Arduino.h>
#include "sonar_reader.h"
#include "../../shared/serial_record.h"

struct Pins {
  uint8_t trigger, echo;
  uint32_t low, high;
};
constexpr Pins sensors[] = {{4, 5, 37000, 39000}, {6, 7, 37000, 39000}};
constexpr unsigned count = sizeof sensors / sizeof sensors[0];
static Schedule<count> schedule;
static wire::Lines input;
static uint32_t session, last;
static void reply(const char *message) {
  char line[wire::capacity];
  size_t n = wire::encode(line, "sonar", session, last, message);
  if (n)
    Serial.write((const uint8_t *)line, n);
}
static void sample(unsigned id) {
  const auto &p = sensors[id];
  while (!schedule.ready(id, micros()))
    delayMicroseconds(20);
  bool busy = digitalRead(p.echo);
  uint32_t start = micros();
  schedule.start(id, start);
  Result result = FAULT;
  uint32_t rise = start, fall = start;
  if (!busy) {
    digitalWrite(p.trigger, HIGH);
    delayMicroseconds(10);
    digitalWrite(p.trigger, LOW);
    while (!digitalRead(p.echo) && micros() - start < deadlineUs) {
    }
    rise = micros();
    while (digitalRead(p.echo) && micros() - start < deadlineUs) {
    }
    fall = micros();
    result = measure(false, start, rise, fall, p.low, p.high);
  }
  char out[48];
  if (result == FAULT)
    snprintf(out, sizeof out, "FAULT %u", id);
  else
    snprintf(out, sizeof out, "%s %u %lu", result == DISTANCE ? "DISTANCE" : "NO_ECHO", id,
             (unsigned long)(fall - rise));
  reply(out);
}
void setup() {
  Serial.begin(115200);
  for (auto p : sensors) {
    pinMode(p.trigger, OUTPUT);
    digitalWrite(p.trigger, LOW);
    pinMode(p.echo, INPUT_PULLDOWN);
  }
}
void loop() {
  wire::Record r;
  while (Serial.available()) {
    if (input.feed(Serial.read(), r) != 1)
      continue;
    if (r.is("sonar", r.id, "hello", 0)) {
      session = r.id;
      last = r.seq;
      reply("ready");
    } else if (r.is("sonar", session, "read", 1) && r.seq > last) {
      uint32_t id;
      if (r.get(0, id) && id < count) {
        last = r.seq;
        sample(id);
      }
    }
  }
}
