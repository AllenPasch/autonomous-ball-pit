import Foundation

@main
struct LinkFailureTests {
    @MainActor static func main() async {
        var disconnects = 0
        let link = WiFiLink(
            onStatus: { _ in preconditionFailure("Unexpected status") },
            onState: { up in precondition(!up); disconnects += 1 },
            url: URL(string: "ws://127.0.0.1:1/")!
        )
        link.start()
        link.send("stop")
        link.send("r 1123456789abcdef 2 0 0")
        try? await Task.sleep(nanoseconds: 600_000_000)
        precondition(disconnects == 1, "Failed send and receive must invalidate one connection")
        link.stop()
        try? await Task.sleep(nanoseconds: 1_200_000_000)
        precondition(disconnects == 2, "A cancelled retry reopened the connection")
        print("PASS failed WebSocket, concurrent sends and cancelled reconnect")
    }
}
