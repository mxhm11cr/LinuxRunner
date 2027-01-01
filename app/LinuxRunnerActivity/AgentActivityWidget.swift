import ActivityKit
import SwiftUI
import WidgetKit

@main struct LinuxRunnerActivityBundle: WidgetBundle {
    var body: some Widget { AgentActivityWidget() }
}

private let clay = Color(red: 0.85, green: 0.47, blue: 0.34)

private struct Look {
    let title: String, symbol: String, color: Color
    init(_ phase: AgentActivityAttributes.Phase) {
        switch phase {
        case .running: (title, symbol, color) = ("Running", "sparkles", clay)
        case .working: (title, symbol, color) = ("Working", "sparkles", clay)
        case .waiting: (title, symbol, color) = ("Needs your answer", "exclamationmark.bubble.fill", .yellow)
        case .done: (title, symbol, color) = ("Finished", "checkmark.circle.fill", .green)
        case .failed: (title, symbol, color) = ("Stopped with an error", "xmark.octagon.fill", .red)
        case .paused: (title, symbol, color) = ("Paused by iOS", "pause.circle.fill", .gray)
        }
    }
}

struct AgentActivityWidget: Widget {
    typealias Context = ActivityViewContext<AgentActivityAttributes>
    var body: some WidgetConfiguration {
        ActivityConfiguration(for: AgentActivityAttributes.self) { context in
            let look = look(context)
            HStack(spacing: 12) {
                icon(context, look, 26)
                text(context, look)
                Spacer(minLength: 8)
                elapsed(context).font(.title3.weight(.semibold))
            }
            .padding(16)
            .widgetURL(Self.link)
        } dynamicIsland: { context in
            let look = look(context)
            return DynamicIsland {
                DynamicIslandExpandedRegion(.leading) { icon(context, look, 26).padding(.leading, 6).frame(maxHeight: .infinity) }
                DynamicIslandExpandedRegion(.center) { text(context, look).frame(maxWidth: .infinity, alignment: .leading) }
                DynamicIslandExpandedRegion(.trailing) { elapsed(context).font(.headline).frame(maxHeight: .infinity) }
            } compactLeading: {
                icon(context, look, 18)
            } compactTrailing: {
                if phase(context) == .working { elapsed(context, width: 44).font(.caption.weight(.semibold)) }
                else { Text(short(phase(context))).font(.caption.weight(.semibold)).foregroundColor(look.color) }
            } minimal: { icon(context, look, 18) }
            .keylineTint(look.color)
            .widgetURL(Self.link)
        }
    }
    private static let link = URL(string: "linuxrunner://agent")

    /// An app that iOS suspended or closed cannot update its activity: once its
    /// last update is stale, work in progress is no longer claimed.
    private func phase(_ context: Context) -> AgentActivityAttributes.Phase {
        if #available(iOS 16.2, *), context.isStale, [.working, .running].contains(context.state.phase) { return .paused }
        return context.state.phase
    }
    private func look(_ context: Context) -> Look { Look(phase(context)) }
    private func short(_ phase: AgentActivityAttributes.Phase) -> String {
        switch phase { case .waiting: return "Answer"; case .done: return "Done"; case .failed: return "Error"; case .paused: return "Paused"; default: return "On" }
    }
    /// While Claude works: a pulsing star, one frame a second. AgentSpinner.ttf
    /// draws the last digit of this timer as a frame and hides the others.
    @ViewBuilder private func icon(_ context: Context, _ look: Look, _ size: CGFloat) -> some View {
        if phase(context) == .working {
            Text(timerInterval: context.state.since...context.state.since.addingTimeInterval(8 * 3600), countsDown: false)
                .font(.custom("AgentSpinner", fixedSize: size)).multilineTextAlignment(.trailing).lineLimit(1)
                .foregroundColor(look.color).frame(width: size, height: size, alignment: .trailing).clipped()
                .accessibilityHidden(true)
        } else { Image(systemName: look.symbol).font(.system(size: size * 0.85)).foregroundColor(look.color) }
    }
    private func text(_ context: Context, _ look: Look) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            let working = phase(context) == .working
            Text(working ? context.state.verb + "…" : context.attributes.agent).font(.headline).lineLimit(1)
            Text(phase(context) == .paused ? "Open LinuxRunner to continue" : !working ? look.title : context.state.detail.isEmpty ? context.attributes.agent : context.state.detail)
                .font(.subheadline).foregroundColor(.secondary).lineLimit(1)
        }
    }
    @ViewBuilder private func elapsed(_ context: Context, width: CGFloat = 64) -> some View {
        if phase(context) == .working {
            Text(timerInterval: context.state.since...context.state.since.addingTimeInterval(8 * 3600), countsDown: false)
                .monospacedDigit().multilineTextAlignment(.trailing).foregroundColor(clay)
                .lineLimit(1).minimumScaleFactor(0.6).frame(width: width, alignment: .trailing)
        }
    }
}
