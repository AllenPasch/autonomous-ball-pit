// Run the relay and the *built* pinned receiver code against RAM-backed devices.
// The mock socket counts every byte the parser takes from its input.
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <strings.h>
#include "relay_state.h"

struct String : std::string {
  using std::string::string;
  String(const std::string &s) : std::string(s) {}
  int indexOf(char c, unsigned i = 0) const { return int(find(c, i)); }
  String substring(int i, int j = -1) const { return substr(i, j < 0 ? npos : j - i); }
  bool startsWith(const String &x) const { return find(x) == 0; }
  bool equalsIgnoreCase(const String &x) const { return !strcasecmp(c_str(), x.c_str()); }
  void trim() { erase(0, find_first_not_of(" ")); }
  void replace(const String &a, const String &b) {
    while (find(a) != npos)
      std::string::replace(find(a), a.size(), b);
  }
  int toInt() { return atoi(c_str()); }
  char charAt(int i) const { return at(i); }
};
static uint32_t now;
uint32_t millis() {
  return now;
}
void delay(unsigned n) {
  now += n;
}
unsigned esp_random() {
  return 0xabcdef;
}
struct SerialPort {
  String in, out;
  size_t available() { return in.size(); }
  int read() {
    int c = in.front();
    in.erase(0, 1);
    return c;
  }
  size_t write(uint8_t *b, size_t n) {
    out.append((char *)b, n);
    return n;
  }
  int availableForWrite() { return 200; }
  void inject(unsigned id, unsigned seq, const char *op) {
    char line[wire::capacity];
    assert(wire::encode(line, "relay", id, seq, op));
    in += line;
  }
} Serial;
namespace ble {
constexpr int CLIENT_ID = 200;
}
int driver = 0, maxPct = 40, effect = 0;
bool updating = false;
struct WiFiClient {
  std::string data;
  size_t pos = 0;
  bool open = true;
  unsigned ip = 222;
  unsigned remoteIP() { return ip; }
  String readStringUntil(char c) {
    auto start = pos;
    while (pos < data.size() && data[pos++] != c) {
    }
    return data.substr(start, pos - start - 1);
  }
  size_t available() { return data.size() - pos; }
  int read() { return available() ? uint8_t(data[pos++]) : -1; }
  unsigned readBytes(void *b, size_t n) {
    n = std::min(n, available());
    memcpy(b, data.data() + pos, n);
    pos += n;
    return n;
  }
  bool connected() { return open; }
  void stop() { open = false; }
  void flush() {}
};
struct {
  int opened = 0, bytes = 0;
  template <class... T> bool begin(T...) {
    opened++;
    return true;
  }
  bool end(bool) { return true; }
  bool hasError() { return false; }
  size_t write(void *, size_t n) {
    bytes += int(n);
    return n;
  }
  void abort() {}
} Update;
struct {
  void restart() {}
} ESP;
struct {
  void loop() {}
} ws;
void pollBle() {
}
#define PROGMEM
#define F(s) s
#define FPSTR(s) s
#define log_v(...)
#define log_e(...)
#define log_d(...)
#define log_w(...)
#define HTTP_METHOD_MAP(X) X(0, GET, GET) X(1, POST, POST)
namespace mime {
enum { txt };
const struct {
  String mimeType;
} mimeTable[] = {{"text/plain"}};
} // namespace mime
enum HTTPMethod { HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_PATCH, HTTP_DELETE, HTTP_ANY };
enum {
  RAW_START,
  RAW_WRITE,
  RAW_END,
  RAW_ABORTED,
  UPLOAD_FILE_START,
  UPLOAD_FILE_WRITE,
  UPLOAD_FILE_END,
  UPLOAD_FILE_ABORTED
};
enum { HTTP_UPLOAD_BUFLEN = 64, HTTP_RAW_BUFLEN = 64, HTTP_MAX_POST_WAIT = 5000, UPDATE_SIZE_UNKNOWN };
struct RequestArgument {
  String key, value;
};
struct HTTPUpload {
  int status;
  String name, type, filename;
  size_t totalSize, currentSize;
  uint8_t buf[64];
};
using HTTPRaw = HTTPUpload;
class WebServer;
struct RequestHandler {
  RequestHandler *next() { return nullptr; }
  bool canHandle(HTTPMethod, String) { return true; }
  bool canRaw(String) { return false; }
  bool canUpload(String) { return true; }
  void raw(WebServer &, String, HTTPRaw &) {}
  std::function<void()> handler;
  void upload(WebServer &, String, HTTPUpload &) { handler(); }
};
struct WebServer {
  bool _parseRequest(WiFiClient &);
  bool _collectHeader(const char *, const char *);
  void _parseArguments(String);
  void _uploadWriteByte(uint8_t);
  int _uploadReadByte(WiFiClient &);
  bool _parseForm(WiFiClient &, String, uint32_t);
  bool _parseFormUploadAborted();
  String urlDecode(const String &);
  RequestHandler task, *_firstHandler = &task, *_currentHandler = nullptr;
  std::unique_ptr<HTTPRaw> _currentRaw, _currentUpload;
  RequestArgument _currentHeaders[1] = {{"X-Grant", ""}}, *_currentArgs = nullptr, *_postArgs = nullptr;
  int _headerKeysCount = 1, _currentArgCount = 0, _postArgsLen = 0, _currentVersion = 0;
  size_t _clientContentLength = 0;
  HTTPMethod _currentMethod = HTTP_ANY;
  String _currentUri, _hostHeader, method = "browser", response;
  bool _chunked = false, auth = true;
  WiFiClient socket;
  int status = 0;
  HTTPUpload &upload() { return *_currentUpload; }
  WiFiClient &client() { return socket; }
  bool authenticate(String, String) { return auth; }
  bool hasArg(String) { return false; }
  String arg(String) { return method; }
  String header(String) { return _currentHeaders[0].value; }
  void sendHeader(String, String) {}
  void send(int code, String, String body) {
    status = code;
    response = body;
  }
  void send_P(int, String, String) {}
  void collectHeaders(const char **, int) {}
  std::function<void()> finish;
  void on(String, HTTPMethod, std::function<void()>) {}
  void on(String, HTTPMethod, std::function<void()> f, std::function<void()> fn) {
    finish = f;
    task.handler = fn;
  }
  ~WebServer() {
    delete[] _currentArgs;
    delete[] _postArgs;
  }
} http;
using ota_error_t = int;
enum { U_FLASH, LOW, OTA_AUTH_ERROR, OTA_BEGIN_ERROR, OTA_IDLE };
struct ArduinoOTAClass {
  int _ota_ip = 222, _state = 0, _size = 256, _cmd = U_FLASH;
  String _partition_label, secret;
  std::function<void(int)> _error_callback;
  void _runUpdate();
  void begin() {}
  void end() {}
  void handle() {}
  void onError(std::function<void(int)> f) { _error_callback = f; }
  void onEnd(std::function<void()>) {}
  void setHostname(String) {}
  void setPassword(String s) { secret = s; }
};
const char *HOSTNAME = "", *OTA_PASSWORD = "", *UPDATE_PAGE = "";
static bool authorised() {
  return http.auth;
}
#include "pi_relay.h"
#include "assisted_update.h"
#include "pinned.h"

static void handshake(unsigned id) {
  Serial.inject(id, 1, "hello");
  serviceRelay();
  serviceUpdate();
  assert(connection == id && !grant.link);
}
static void attempt(const char *answer) {
  http.socket = {};
  Serial.inject(connection, sequence + 1, answer);
  permission();
}
static size_t post(const String &key) {
  std::string body = "--part\r\nContent-Disposition: form-data; name=\"firmware\"; "
                     "filename=\"test.bin\"\r\nContent-Type: application/octet-stream\r\n\r\n";
  body += std::string(170, 'x') + "\r\n--part--\r\n";
  std::string headers =
      "POST /update HTTP/1.1\r\nContent-Type: multipart/form-data; boundary=part\r\nContent-Length: " +
      std::to_string(body.size()) + "\r\nX-Grant: " + key + "\r\n\r\n";
  http.socket = {headers + body};
  if (http._parseRequest(http.socket))
    http.finish();
  serviceUpdate();
  assert(http.socket.pos >= headers.size());
  return http.socket.pos - headers.size();
}
int main() {
  setupUpdatePage();
  handshake(1);
  setDriver(0);
  now = 100;
  serviceRelay();
  auto old = outstanding;
  stopAll();
  Serial.inject(1, old, "state 11259375 ffff123456789abc 0 15 Ready 0 0 0 0 4020 260 30 0 0 1");
  serviceRelay();
  assert(stopStatus == 1 && state.age(now) < 0);
  now = 200;
  serviceRelay();
  Serial.inject(1, outstanding,
                "state 11259375 ffff123456789abc 0 15 Wheel_feedback_lost 0 0 0 0 4020 260 30 0 0 1");
  serviceRelay();
  assert(stopStatus == 2 && state.age(now) == 30);
  char json[480];
  for (int id : {0, ble::CLIENT_ID}) {
    statusFor(id, now, {}, 0, json, sizeof json);
    assert(strstr(json, "\"stop\":2") && strstr(json, "\"key\":\"\""));
    assert(bool(strstr(json, "ffff123456789abc")) == (id == 0));
  }
  attempt("denied");
  assert(post("invalid") == 0 && Update.opened == 0);
  handshake(2);
  attempt("granted");
  String token = http.response;
  assert(post("wrong") == 0 && Update.opened == 0);
  assert(post(token) > 170 && Update.opened == 1 && Update.bytes == 170);
  assert(post(token) == 0);
  handshake(3);
  attempt("granted");
  token = http.response;
  now += 10000;
  assert(post(token) == 0 && Update.opened == 1);
  handshake(4);
  http.method = "ota";
  attempt("granted");
  assert(receiver && receiver->secret == http.response && Update.opened == 1);
  receiver->_runUpdate();
  assert(Update.opened == 2);
  receiver->_runUpdate();
  assert(Update.opened == 2);
  handshake(5);
  attempt("granted");
  now += 10000;
  receiver->_runUpdate();
  assert(Update.opened == 2);
  handshake(6);
  permission(); // dropped reply
  assert(!connection && !grant.link);
  puts("PASS assisted USB, status, stale reply, Stop, multipart parser and OTA start guard");
}
