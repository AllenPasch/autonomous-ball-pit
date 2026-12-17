// One acknowledged write in flight. A newer hold may replace an unsent
// hold, but never the first release that must precede it.
struct BLESendQueue {
    private var waiting: [String] = []
    private var busy = false
    private var released = false

    mutating func push(_ text: String) {
        if text == "stop" || text == "hard-stop" {
            released = false
            waiting = [waiting.contains("hard-stop") ? "hard-stop" : text]
        } else if text.hasPrefix("r ") {
            released = true
            waiting.removeAll { $0.hasPrefix("d ") || $0.hasPrefix("confirm ") }
            if !waiting.contains(where: { $0.hasPrefix("r ") }) { waiting.append(text) }
        } else if text.hasPrefix("d ") {
            guard released else { return }
            waiting.removeAll { $0.hasPrefix("d ") || $0.hasPrefix("confirm ") }
            waiting.append(text)
        } else if text.hasPrefix("confirm ") {
            waiting.removeAll { $0.hasPrefix("confirm ") }
            if waiting.count < 8 { waiting.append(text) }
        } else if waiting.count < 8 {
            waiting.append(text)
        }
    }

    mutating func writeNext(_ write: (String) -> Void) {
        guard !busy, !waiting.isEmpty else { return }
        busy = true
        write(waiting.removeFirst())
    }

    mutating func complete(_ success: Bool) {
        busy = false
        if !success { self = BLESendQueue() }
    }
}
