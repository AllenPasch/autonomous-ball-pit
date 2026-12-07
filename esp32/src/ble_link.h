// Bluetooth LE link for the native app. Same text protocol as the WebSocket:
//   write  CMD_UUID     "<seq> <speed%> <steer%>", "stop", "claim", "max <pct>", "fw 0|1", "fx <effect>"
//   notify STATUS_UUID  status JSON (same as the WebSocket push)
// Pairing needs the 6-digit BLE_PASSKEY (secrets.h); commands require an encrypted, authenticated link.
// One BLE central at a time. NimBLE callbacks run in their own task, so events go through a queue
// and are handled in loop().
#pragma once
#include <NimBLEDevice.h>
#include <freertos/queue.h>

namespace ble {

constexpr const char *SERVICE_UUID = "6b1d0001-5f1a-4d2e-9c55-ba11b17b0a11";
constexpr const char *CMD_UUID = "6b1d0002-5f1a-4d2e-9c55-ba11b17b0a11";
constexpr const char *STATUS_UUID = "6b1d0003-5f1a-4d2e-9c55-ba11b17b0a11";
constexpr int CLIENT_ID = 200;  // driver id used for the BLE central

struct Event {
  char text[32];  // "\x01" connected, "\x02" disconnected, else a command
};

inline QueueHandle_t queue = nullptr;
inline NimBLECharacteristic *status = nullptr;
inline volatile bool connected = false;

inline void push(const char *t, size_t n) {
  Event e{};
  if (n >= sizeof e.text) n = sizeof e.text - 1;
  memcpy(e.text, t, n);
  xQueueSend(queue, &e, 0);
}

class ServerCb : public NimBLEServerCallbacks {
  // Only an encrypted, authenticated (PIN-paired) central counts as connected and may take the driver slot.
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    if (!info.isEncrypted() || !info.isAuthenticated()) {
      NimBLEDevice::getServer()->disconnect(info.getConnHandle());
      return;
    }
    connected = true;
    push("\x01", 1);
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override {
    if (connected) push("\x02", 1);
    connected = false;
    NimBLEDevice::startAdvertising();
  }
};

class CmdCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *c, NimBLEConnInfo &) override {
    NimBLEAttValue v = c->getValue();
    push((const char *)v.data(), v.length());
  }
};

inline void begin(const char *name, uint32_t passkey) {
  queue = xQueueCreate(16, sizeof(Event));
  NimBLEDevice::init(name);
  NimBLEDevice::setMTU(247);
  NimBLEDevice::setSecurityAuth(true, true, true);  // bond, MITM, secure connections
  NimBLEDevice::setSecurityPasskey(passkey);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEServer *server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCb());
  NimBLEService *svc = server->createService(SERVICE_UUID);
  NimBLECharacteristic *cmd = svc->createCharacteristic(
      CMD_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN);
  cmd->setCallbacks(new CmdCb());
  status = svc->createCharacteristic(STATUS_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY |
                                                      NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN);
  svc->start();
  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setName(name);
  adv->enableScanResponse(true);
  adv->start();
}

inline bool next(Event &e) { return queue && xQueueReceive(queue, &e, 0) == pdTRUE; }

inline void send(const char *json) {
  if (!connected || !status) return;
  status->setValue((const uint8_t *)json, strlen(json));
  status->notify();
}

}  // namespace ble
