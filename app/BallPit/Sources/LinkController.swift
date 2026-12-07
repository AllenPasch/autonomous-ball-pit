import Foundation
import SwiftUI

/// Connection to the ball pit over Wi-Fi (WebSocket) or Bluetooth LE. Both carry the same text
/// protocol as the ESP32 web page (see esp32/README.md), so the control UI does not care which is used.
@MainActor
final class LinkController: ObservableObject {
    enum Mode: String { case wifi, ble }

    @Published var showPicker = false
    private(set) var mode: Mode
    private(set) var isUp = false

    /// Set by the web view: delivers status JSON and link changes to the page.
    var toPage: ((String) -> Void)?

    private lazy var wifi = WiFiLink(
        onStatus: { [weak self] json in self?.deliver(status: json) },
        onState: { [weak self] up in self?.setUp(up, for: .wifi) })
    private lazy var ble = BLELink(
        onStatus: { [weak self] json in self?.deliver(status: json) },
        onState: { [weak self] up in self?.setUp(up, for: .ble) })

    init() {
        mode = Mode(rawValue: UserDefaults.standard.string(forKey: "link") ?? "") ?? .wifi
    }

    /// The page finished loading: start the chosen link and tell the page its state.
    func pageReady() {
        start()
        pushLink()
    }

    func use(_ newMode: Mode) {
        guard newMode != mode else { return }
        stop()
        mode = newMode
        UserDefaults.standard.set(newMode.rawValue, forKey: "link")
        isUp = false
        pushLink()
        start()
    }

    func send(_ text: String) {
        switch mode {
        case .wifi: wifi.send(text)
        case .ble: ble.send(text)
        }
    }

    private func start() {
        switch mode {
        case .wifi: wifi.start()
        case .ble: ble.start()
        }
    }

    private func stop() {
        wifi.stop()
        ble.stop()
    }

    private func setUp(_ up: Bool, for source: Mode) {
        guard source == mode, up != isUp else { return }
        isUp = up
        pushLink()
    }

    private func deliver(status json: String) {
        guard let literal = Self.jsString(json) else { return }
        toPage?("window.ballpit && window.ballpit.status(\(literal))")
    }

    private func pushLink() {
        toPage?("window.ballpit && window.ballpit.link(\(isUp), '\(mode.rawValue)')")
    }

    /// JSON-encodes a string so it can be pasted into JavaScript safely.
    private static func jsString(_ s: String) -> String? {
        guard let data = try? JSONEncoder().encode(s) else { return nil }
        return String(data: data, encoding: .utf8)
    }
}
