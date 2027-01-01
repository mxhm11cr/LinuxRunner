import ActivityKit
import SwiftUI
import UIKit

/// Shows the agent session in the Dynamic Island and on the Lock Screen (needs
/// a build with the Live Activity extension: LINUXRUNNER_ACTIVITY=YES).
///
/// Claude Code reports what it does through hooks that LinuxRunner passes only
/// to the session it starts (GUISupport.bundle/agent-hooks.json); each hook
/// overwrites one status file, read here once a second. The other agents only
/// show that they are running. The activity exists while there is something to
/// follow: an answer that arrives while LinuxRunner is on screen ends it.
@objc(LRAgentActivity) @MainActor final class AgentActivity: NSObject {
    static let shared = AgentActivity()
    private typealias Phase = String
    private var agent = "", phase: Phase = "idle", detail = "", since = Date(), changed = Date()
    private var paused = false
    private var verb = verbs[0]
    private var assumed: Date?   // shown as working before a hook said so
    private var status: URL?, statusDate: Date?
    private var timer: Timer?
    private var pushed = Date.distantPast
    private var assertion = UIBackgroundTaskIdentifier.invalid
    private var observers: [NSObjectProtocol] = []
    private var leftAt: Date?, lastRan: Date?, frozenAt: Date?   // how long iOS let the app run in the background
    private static let verbs = ["Thinking", "Brewing", "Tinkering", "Pondering", "Doodling", "Simmering", "Weaving", "Puzzling", "Noodling", "Crafting",
                                "Sketching", "Untangling", "Percolating", "Stitching", "Whittling", "Conjuring", "Mulling", "Polishing", "Juggling", "Composing"]

    private override init() {
        super.init()
        let center = NotificationCenter.default
        observers = [
            center.addObserver(forName: UIApplication.willResignActiveNotification, object: nil, queue: .main) { [weak self] _ in MainActor.assumeIsolated { self?.resignActive() } },
            center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in MainActor.assumeIsolated { self?.enterBackground() } },
            center.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in MainActor.assumeIsolated { self?.becomeActive() } },
        ]
    }

    /// At launch: the sessions of an earlier run ended with it.
    @objc static func removeOld() {
        guard #available(iOS 16.2, *) else { return }
        Task { for activity in Activity<AgentActivityAttributes>.activities { await activity.end(nil, dismissalPolicy: .immediate) } }
    }

    static var available: Bool {
        guard #available(iOS 16.2, *) else { return false }
        return ActivityAuthorizationInfo().areActivitiesEnabled
    }

    /// The name of the status file for a new Claude Code session.
    func statusID(for agent: String) -> String? {
        guard agent == "claude", Self.available, let support = try? LRGUIViewController.prepareSupport() else { status = nil; return nil }
        // A session that ended with the app could not remove its file.
        let folder = support.appendingPathComponent("iphone-requests")
        for name in (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? [] where name.hasPrefix("agent-") && name.hasSuffix(".status") {
            try? FileManager.default.removeItem(at: folder.appendingPathComponent(name))
        }
        let id = UUID().uuidString
        status = support.appendingPathComponent("iphone-requests/agent-\(id).status")
        return id
    }
    func begin(_ agent: String) {
        guard Self.available else { return }
        self.agent = AgentSession.name(agent); statusDate = nil; paused = false
        set(status == nil ? "running" : "idle")
        timer?.invalidate()
        let timer = Timer(timeInterval: 1, repeats: true) { [weak self] _ in MainActor.assumeIsolated { self?.tick() } }
        RunLoop.main.add(timer, forMode: .common); self.timer = timer
    }
    func end() {
        timer?.invalidate(); timer = nil
        if let status { try? FileManager.default.removeItem(at: status) }
        status = nil; phase = "idle"; paused = false; assumed = nil
        remove(); endAssertion()
    }

    // MARK: Status
    private func tick() {
        readStatus()
        if let since = assumed, Date().timeIntervalSince(since) > 15 { assumed = nil; set("idle") }   // it was not a prompt
        // Typing answers a question before the next hook reports it.
        if phase == "waiting", let typed = AgentSession.shared.controller?.terminal?.lastTyped, typed > changed { set("working") }
        let left = UIApplication.shared.backgroundTimeRemaining
        if let last = lastRan, frozenAt == nil {
            // A gap between two ticks: iOS had suspended the app.
            if Date().timeIntervalSince(last) > 4 { frozenAt = last }
        }
        if leftAt != nil { lastRan = Date() }
        if UIApplication.shared.applicationState == .background, left < 5, !paused {
            // iOS is about to suspend the app, and Linux with it.
            paused = true
            LRRuntimeBridge.logCategory("AGENT", event: "Live Activity: paused, background time ends")
            push()
        } else if phase == "working", Date().timeIntervalSince(pushed) > 5 {
            verb = Self.verbs.filter { $0 != verb }.randomElement() ?? verb
            push()
        } else if phase == "running", Date().timeIntervalSince(pushed) > 60 { push() }
    }
    private func readStatus() {
        guard let status, let date = (try? FileManager.default.attributesOfItem(atPath: status.path))?[.modificationDate] as? Date, date != statusDate,
              let data = try? Data(contentsOf: status), let event = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }   // a hook may still be writing
        statusDate = date; assumed = nil
        let subagent = event["agent_id"] != nil
        let tool = event["tool_name"] as? String ?? ""
        switch event["hook_event_name"] as? String {
        case "UserPromptSubmit": since = Date(); set("working")
        case "PreToolUse" where ["AskUserQuestion", "ExitPlanMode"].contains(tool), "PermissionRequest": set("waiting")
        // Background subagents go on after the answer; the answer stays.
        case "PreToolUse" where !subagent || phase == "working": set("working", Self.describe(tool, event["tool_input"] as? [String: Any] ?? [:]))
        case "PostToolUse" where !subagent || phase == "waiting": set("working")
        case "Notification": set("waiting")
        case "Stop": set("done")
        case "StopFailure": set("failed")
        case "SessionStart", "Interrupt": set("idle")
        default: break
        }
    }
    private static func describe(_ tool: String, _ input: [String: Any]) -> String {
        let file = ((input["file_path"] ?? input["notebook_path"]) as? String).map { ($0 as NSString).lastPathComponent } ?? "a file"
        switch tool {
        case "Edit", "MultiEdit", "NotebookEdit": return "Editing \(file)"
        case "Write": return "Writing \(file)"
        case "Read": return "Reading \(file)"
        case "Grep", "Glob": return "Searching files"
        case "WebSearch", "WebFetch": return "Reading the web"
        case "Agent", "Task": return "Running a subagent"
        default: return ""   // commands are not shown: they may hold secrets
        }
    }
    private func set(_ phase: Phase, _ detail: String = "") {
        guard phase != self.phase || detail != self.detail else { return }
        let alert = phase != self.phase
        if phase == "working", self.phase == "idle" || self.phase == "done" || self.phase == "failed" { since = Date() }
        self.phase = phase; self.detail = detail; changed = Date()
        show(alert: alert)
    }

    // MARK: App state
    private var onScreen: Bool { UIApplication.shared.applicationState == .active }
    /// An activity can only start while the app is on screen. When the user sends
    /// a prompt and leaves at once, Claude's hook would report it too late.
    private func resignActive() {
        if status != nil, ["idle", "done", "failed"].contains(phase), let sent = AgentSession.shared.controller?.terminal?.lastReturn,
           sent > changed, Date().timeIntervalSince(sent) < 5 {
            assumed = Date(); set("working")
        } else { show() }
    }
    private func enterBackground() {
        guard timer != nil, assertion == .invalid else { return }
        leftAt = Date(); lastRan = Date(); frozenAt = nil
        assertion = UIApplication.shared.beginBackgroundTask(withName: "LinuxRunner agent") { [weak self] in self?.endAssertion() }
    }
    private func becomeActive() {
        if let leftAt, let lastRan {
            let stopped = frozenAt ?? (Date().timeIntervalSince(lastRan) > 4 ? lastRan : nil)
            LRRuntimeBridge.logCategory("AGENT", event: "in background for \(Int(Date().timeIntervalSince(leftAt))) s, " + (stopped.map { "suspended by iOS after \(Int($0.timeIntervalSince(leftAt))) s" } ?? "not suspended"))
        }
        leftAt = nil; lastRan = nil
        endAssertion(); paused = false
        show()
    }
    private func endAssertion() {
        guard assertion != .invalid else { return }
        UIApplication.shared.endBackgroundTask(assertion); assertion = .invalid
    }

    // MARK: Activity
    private func show(alert: Bool = false) {
        guard timer != nil, #available(iOS 16.2, *) else { return }
        guard ["working", "running", "waiting"].contains(phase) || (phase != "idle" && !onScreen) else { remove(); return }
        if activities.isEmpty, UIApplication.shared.applicationState != .background, let content = content() {
            do { _ = try Activity.request(attributes: AgentActivityAttributes(agent: agent), content: content); pushed = Date() }
            catch { LRRuntimeBridge.logCategory("AGENT", event: "Live Activity not started: \(error.localizedDescription)") }
        } else { push(alert: alert && !onScreen) }
    }
    @available(iOS 16.2, *) private var activities: [Activity<AgentActivityAttributes>] {
        Activity<AgentActivityAttributes>.activities.filter { $0.activityState == .active || $0.activityState == .stale }
    }
    @available(iOS 16.2, *) private func content() -> ActivityContent<AgentActivityAttributes.ContentState>? {
        guard let phase = AgentActivityAttributes.Phase(rawValue: paused && ["working", "running"].contains(phase) ? "paused" : phase) else { return nil }
        return ActivityContent(state: .init(phase: phase, verb: verb, detail: detail, since: since), staleDate: Date().addingTimeInterval(180))
    }
    private func push(alert: Bool = false) {
        guard #available(iOS 16.2, *), let content = content() else { return }
        pushed = Date()
        let texts = ["waiting": "Needs your answer", "done": "Finished", "failed": "Stopped with an error"]
        let configuration = alert ? texts[phase].map { AlertConfiguration(title: "\(agent)", body: "\($0)", sound: .default) } : nil
        let activities = activities
        Task { for activity in activities { await activity.update(content, alertConfiguration: configuration) } }
    }
    private func remove() {
        guard #available(iOS 16.2, *) else { return }
        let activities = activities
        Task { for activity in activities { await activity.end(nil, dismissalPolicy: .immediate) } }
    }

    /// A tap on the activity.
    @objc static func open(in window: UIWindow?) {
        let session = AgentSession.shared
        guard session.running, let controller = session.controller, controller.viewIfLoaded?.window == nil, var top = window?.rootViewController else { return }
        while let next = top.presentedViewController { top = next }
        let screen = UIHostingController(rootView: TerminalScreen(controller: controller))
        screen.modalPresentationStyle = .fullScreen
        top.present(screen, animated: true)
    }
}
