import SwiftUI
import WebKit

/// Hosts esp32/web/index.html (bundled) and bridges it to LinkController:
/// page -> app: window.webkit.messageHandlers.ballpit.postMessage({type, ...})
/// app -> page: window.ballpit.status(json) and window.ballpit.link(up, mode)
final class ControlBridge: NSObject, WKScriptMessageHandler {
    let link: LinkController
    weak var webView: WKWebView?

    init(link: LinkController) {
        self.link = link
    }

    func makeWebView() -> WKWebView {
        let config = WKWebViewConfiguration()
        config.userContentController.add(self, name: "ballpit")
        let view = WKWebView(frame: .zero, configuration: config)
        #if os(iOS)
        view.scrollView.isScrollEnabled = false
        view.scrollView.contentInsetAdjustmentBehavior = .never
        view.isOpaque = false
        view.backgroundColor = .clear
        #else
        view.setValue(false, forKey: "drawsBackground")
        #endif
        webView = view
        Task { @MainActor in
            link.toPage = { [weak view] js in view?.evaluateJavaScript(js) }
        }
        if let url = Bundle.main.url(forResource: "index", withExtension: "html") {
            view.loadFileURL(url, allowingReadAccessTo: url.deletingLastPathComponent())
        }
        return view
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let body = message.body as? [String: Any], let type = body["type"] as? String else { return }
        Task { @MainActor in
            switch type {
            case "ready": link.pageReady()
            case "send": if let text = body["text"] as? String { link.send(text) }
            case "link": if let m = body["mode"] as? String, let mode = LinkController.Mode(rawValue: m) { link.use(mode) }
            case "linkMenu": link.showPicker = true
            case "haptic": Haptics.play(body["kind"] as? String ?? "")
            default: break
            }
        }
    }
}

enum Haptics {
    static func play(_ kind: String) {
        #if os(iOS)
        if kind == "stop" {
            UINotificationFeedbackGenerator().notificationOccurred(.warning)
        } else {
            UIImpactFeedbackGenerator(style: .light).impactOccurred()
        }
        #endif
    }
}

#if os(iOS)
struct ControlWebView: UIViewRepresentable {
    let link: LinkController
    func makeCoordinator() -> ControlBridge { ControlBridge(link: link) }
    func makeUIView(context: Context) -> WKWebView { context.coordinator.makeWebView() }
    func updateUIView(_ view: WKWebView, context: Context) {}
}
#else
struct ControlWebView: NSViewRepresentable {
    let link: LinkController
    func makeCoordinator() -> ControlBridge { ControlBridge(link: link) }
    func makeNSView(context: Context) -> WKWebView { context.coordinator.makeWebView() }
    func updateNSView(_ view: WKWebView, context: Context) {}
}
#endif
