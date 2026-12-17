#pragma once
// These symbols live in the guarded, build-local receiver sources. An
// unguarded library cannot link an assisted image.
extern void browserGuardLinked();
extern void otaGuardLinked();

bool assistedBrowserStart(WebServer &server, bool multipart) {
  serviceRelay();
  return multipart && server.authenticate("ballpit", OTA_PASSWORD) && credential.length() == 32 &&
         server.header("X-Grant") == credential &&
         grant.consume(connection, server.client().remoteIP(), false, millis());
}

bool assistedOTAStart(uint32_t ip) {
  serviceRelay();
  return grant.consume(connection, ip, true, millis());
}

static void permission() {
  if (!authorised())
    return;
  auto method = http.arg("method");
  if ((method != "browser" && method != "ota") || !connection || grant.link || closeReceiver)
    return http.send(409, "text/plain", "No permission");
  const uint32_t client = http.client().remoteIP();
  if (!grant.ask(connection, sequence + 1, millis(), client, method == "ota") || !forward("upload"))
    return http.send(409, "text/plain", "Relay unavailable");
  while (grant.link && !grant.granted) {
    if (!http.client().connected()) {
      resetRelay();
      return;
    }
    ws.loop();
    pollBle();
    serviceRelay();
    delay(1);
  }
  if (!grant.granted)
    return http.send(409, "text/plain", "Drive controls active or standstill unconfirmed");
  char key[33];
  for (int i = 0; i < 4; i++)
    snprintf(key + i * 8, 9, "%08lx", (unsigned long)esp_random());
  credential = key;
  if (grant.ota) {
    receiver.reset(new ArduinoOTAClass);
    receiver->setHostname(HOSTNAME);
    receiver->setPassword(key);
    receiver->onError([](ota_error_t) { resetRelay(); });
    receiver->onEnd([] { closeReceiver = true; });
    receiver->begin();
  }
  http.sendHeader("Cache-Control", "no-store");
  http.send(200, "text/plain", credential);
}

static void setupUpdatePage() {
  browserGuardLinked();
  otaGuardLinked();
  const char *names[] = {"X-Grant"};
  http.collectHeaders(names, 1);
  http.on("/permission", HTTP_POST, permission);
  http.on("/update", HTTP_GET, [] {
    if (authorised())
      http.send_P(200, "text/html", UPDATE_PAGE);
  });
  http.on(
      "/update", HTTP_POST,
      [] {
        bool ok = grant.active && updating && !Update.hasError() && Update.end(true);
        http.send(ok ? 200 : 409, "text/plain", ok ? "OK, restarting" : "Update refused");
        if (ok) {
          delay(300);
          ESP.restart();
        }
        if (updating)
          Update.abort();
        updating = false;
        resetRelay();
      },
      [] {
        HTTPUpload &u = http.upload();
        if (!grant.active || grant.ota)
          return;
        if (u.status == UPLOAD_FILE_START && !updating)
          updating = Update.begin(UPDATE_SIZE_UNKNOWN);
        else if (u.status == UPLOAD_FILE_WRITE && updating &&
                 Update.write(u.buf, u.currentSize) == u.currentSize)
          return;
        else if (u.status == UPLOAD_FILE_END && updating)
          return;
        else {
          Update.abort();
          updating = false;
          resetRelay();
        }
      });
}

static void serviceUpdate() {
  // A malformed multipart body can end without invoking the final callback.
  if (grant.active && !grant.ota) {
    if (updating)
      Update.abort();
    updating = false;
    resetRelay();
  }
  if (closeReceiver) {
    if (receiver) {
      receiver->end();
      receiver.reset();
    }
    closeReceiver = false;
  }
  if (receiver && grant.granted)
    receiver->handle();
}
