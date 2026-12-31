import ActivityKit
import Foundation

/// What the coding agent is doing, for the Dynamic Island and the Lock Screen.
/// Compiled into both LinuxRunner and its Live Activity extension.
@available(iOS 16.1, *)
struct AgentActivityAttributes: ActivityAttributes {
    enum Phase: String, Codable { case running, working, waiting, done, failed, paused }
    struct ContentState: Codable, Hashable {
        var phase: Phase
        var verb: String
        var detail: String
        var since: Date
    }
    let agent: String
}
