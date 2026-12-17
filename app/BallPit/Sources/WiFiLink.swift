import Foundation

/// WebSocket to the ESP32 hotspot (ws://192.168.4.1:81). Reconnects every second while started.
@MainActor
final class WiFiLink {
    private let url: URL
    private let onStatus: (String) -> Void
    private let onState: (Bool) -> Void
    private var task: URLSessionWebSocketTask?
    private var running = false
    private var generation = 0

    init(onStatus: @escaping (String) -> Void, onState: @escaping (Bool) -> Void,
         url: URL = URL(string: "ws://192.168.4.1:81/")!) {
        self.url = url
        self.onStatus = onStatus
        self.onState = onState
    }

    func start() {
        guard !running else { return }
        running = true
        connect()
    }

    func stop() {
        running = false
        generation += 1
        task?.cancel(with: .goingAway, reason: nil)
        task = nil
        onState(false)
    }

    func send(_ text: String) {
        let gen = generation
        task?.send(.string(text)) { [weak self] error in
            guard error != nil else { return }
            Task { @MainActor in self?.disconnected(gen) }
        }
    }

    private func disconnected(_ gen: Int) {
        guard running, gen == generation else { return }
        generation += 1
        let retry = generation
        task?.cancel(with: .goingAway, reason: nil)
        task = nil
        onState(false)
        Task { @MainActor in
            try? await Task.sleep(nanoseconds: 1_000_000_000)
            if retry == generation { connect() }
        }
    }

    private func connect() {
        guard running else { return }
        generation += 1
        let gen = generation
        let config = URLSessionConfiguration.ephemeral
        config.timeoutIntervalForRequest = 3
        let t = URLSession(configuration: config).webSocketTask(with: url)
        task = t
        t.resume()
        receive(t, gen: gen, first: true)
    }

    private func receive(_ t: URLSessionWebSocketTask, gen: Int, first: Bool) {
        t.receive { [weak self] result in
            Task { @MainActor in
                guard let self, gen == self.generation else { return }
                switch result {
                case .success(let message):
                    if first { self.onState(true) }
                    if case .string(let json) = message { self.onStatus(json) }
                    self.receive(t, gen: gen, first: false)
                case .failure:
                    self.disconnected(gen)
                }
            }
        }
    }
}
