import SwiftUI

/// How far a Recomp build is, with Cancel
struct RecompBuildProgressRow: View {
    let progress: RecompBuildProgress
    let isCancelling: Bool
    let onCancel: () -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Text(isCancelling ? "Cancelling…" : progress.stage)
                    .font(.callout.weight(.medium))
                Spacer()
                Text("\(progress.percent)%")
                    .font(.callout.weight(.semibold).monospacedDigit())
                // Start Fresh deletes files at 0%, which can't be stopped partway
                Button("Cancel", action: onCancel)
                    .disabled(isCancelling || progress.fraction == 0)
            }
            ProgressView(value: min(max(progress.fraction, 0.0), 1.0), total: 1.0)
                .progressViewStyle(.linear)
        }
    }
}

/// What to do next with Recomp, and the button for it
struct RecompStatusRow: View {
    let status: RecompStatus
    let action: HomeAction?

    var body: some View {
        HStack(spacing: 12) {
            Image(systemName: status.icon)
                .font(.title3)
                .foregroundStyle(status.color)
            VStack(alignment: .leading, spacing: 2) {
                Text(status.title)
                    .font(.callout.weight(.semibold))
                Text(status.detail)
                    .font(.callout)
                    .opacity(0.8)
                    .fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 12)
            if let action {
                Button(action.title, action: action.perform)
                    .buttonStyle(.borderedProminent)
                    .accessibilityIdentifier(action.title)
            }
        }
    }
}

struct RecompStatus {
    let icon: String
    let color: Color
    let title: String
    let detail: String
}

/// The log of a Recomp build, and ways to delete earlier work. Shown on the Launch tab and in
/// Choose Your Game.
struct RecompBuildDetails: View {
    let isBuilding: Bool
    let log: String
    let hasBuildCache: Bool
    let hasEarlierWork: Bool
    let canBuild: Bool
    let onClearCache: () -> Void
    /// Deletes everything earlier builds made, then builds again if true
    let onStartFresh: (Bool) -> Void
    @State private var showLog = false
    @State private var askStartFresh = false

    var body: some View {
        if !log.isEmpty {
            DisclosureGroup("Build Log", isExpanded: $showLog) {
                ScrollView {
                    Text(verbatim: log)
                        .font(.system(size: 11, design: .monospaced))
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .textSelection(.enabled)
                }
                .defaultScrollAnchor(.bottom)
                .frame(height: 140)
                .padding(8)
                .background(Color.black.opacity(0.15), in: RoundedRectangle(cornerRadius: 6))
            }
        }

        if hasBuildCache && !isBuilding {
            HStack {
                Text("The build cache holds downloaded source and compiled files. Your finished build, game files and saves stay when you clear it.")
                    .font(.caption)
                    .opacity(0.8)
                    .fixedSize(horizontal: false, vertical: true)
                Spacer()
                Button("Clear Build Cache", action: onClearCache)
            }
        }

        if hasEarlierWork && !isBuilding {
            HStack {
                Text("Still not working after a rebuild? Start Fresh deletes everything earlier builds made. Your saves and your own copy of the game stay.")
                    .font(.caption)
                    .opacity(0.8)
                    .fixedSize(horizontal: false, vertical: true)
                Spacer()
                Button("Start Fresh…") { askStartFresh = true }
            }
            .alert("Start fresh?", isPresented: $askStartFresh) {
                if canBuild {
                    Button("Delete and Rebuild", role: .destructive) { onStartFresh(true) }
                }
                Button("Delete Only", role: .destructive) { onStartFresh(false) }
                Button("Cancel", role: .cancel) {}
            } message: {
                Text("This deletes the finished build, the downloaded source and tools, and the compiled files. It deletes the unpacked GOG files too if the game you chose above can replace them. The next build takes longer. Your saves and your own copy of the game stay.")
            }
        }
    }
}
