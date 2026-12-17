"""Install two pre-body checks in build-local copies of the pinned Arduino 2.0.17 sources."""

from pathlib import Path

Import("env")  # noqa: F821


def guarded(env, node):
    src = Path(node.srcnode().get_abspath())
    text = src.read_text()
    if src.name == "Parsing.cpp":
        anchor = "    if (!isForm && _currentHandler && _currentHandler->canRaw(_currentUri))"
        hook = """    if (_currentUri == "/update") {
      extern bool assistedBrowserStart(WebServer &, bool);
      if (!assistedBrowserStart(*this, isForm)) { client.stop(); return false; }
    } else if (_clientContentLength != 0 || isForm) { client.stop(); return false; }
"""
        marker = "browserGuardLinked"
    else:
        anchor = "    if (!Update.begin(_size, _cmd, -1, LOW, partition_label))"
        hook = """    extern bool assistedOTAStart(uint32_t);
    if (_cmd != U_FLASH || !assistedOTAStart(_ota_ip)) {
        if (_error_callback) _error_callback(OTA_AUTH_ERROR);
        _state = OTA_IDLE;
        return;
    }
"""
        marker = "otaGuardLinked"
    if text.count(anchor) != 1:
        raise RuntimeError(f"Unknown upload receiver {src}")
    dest = Path(env.subst("$BUILD_DIR")) / "guarded" / src.name
    dest.parent.mkdir(parents=True, exist_ok=True)
    code = text.replace(anchor, hook + anchor) + f"\nvoid {marker}() {{}}\n"
    if not dest.exists() or code != dest.read_text():
        dest.write_text(code)
    return env.File(str(dest.resolve()))


env.AddBuildMiddleware(guarded, "*/WebServer/src/Parsing.cpp")  # noqa: F821
env.AddBuildMiddleware(guarded, "*/ArduinoOTA/src/ArduinoOTA.cpp")  # noqa: F821
