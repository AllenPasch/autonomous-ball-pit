import SwiftUI

@main
struct BallPitApp: App {
    @StateObject private var link = LinkController()

    var body: some Scene {
        WindowGroup {
            ControlScreen()
                .environmentObject(link)
        }
        #if os(macOS)
        .defaultSize(width: 1100, height: 560)
        #endif
    }
}

/// Full-screen control UI (the same page the ESP32 serves) plus the native connection picker.
struct ControlScreen: View {
    @EnvironmentObject private var link: LinkController
    @Environment(\.scenePhase) private var scenePhase

    var body: some View {
        ControlWebView(link: link)
            .onChange(of: scenePhase, initial: true) { _, phase in link.setActive(phase == .active) }
            .ignoresSafeArea()
            .background(Color(red: 0x17 / 255, green: 0x19 / 255, blue: 0x3a / 255))
            #if os(iOS)
            .statusBarHidden()
            .persistentSystemOverlays(.hidden)
            #endif
            .confirmationDialog("Connect to the ball pit", isPresented: $link.showPicker, titleVisibility: .visible) {
                Button("Wi-Fi (network “ballpit”)") { link.use(.wifi) }
                Button("Bluetooth") { link.use(.ble) }
                Button("Cancel", role: .cancel) {}
            } message: {
                Text("Bluetooth asks for the pit's 6-digit PIN the first time.")
            }
    }
}
