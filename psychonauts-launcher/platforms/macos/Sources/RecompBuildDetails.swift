import SwiftUI

/// What a Recomp build is doing: its progress with Cancel, its log, and the build cache. Shown on
/// the Launch tab and in Choose Your Game.
struct RecompBuildDetails: View {
    let isBuilding: Bool
    let isCancelling: Bool
    let progress: RecompBuildProgress
    let log: String
    let hasBuildCache: Bool
    let onCancel: () -> Void
    let onClearCache: () -> Void
    @State private var showLog = false

    var body: some View {
        if isBuilding {
            VStack(alignment: .leading, spacing: 6) {
                HStack {
                    Text(isCancelling ? "Cancelling…" : progress.stage)
                        .font(.callout.weight(.medium))
                    Spacer()
                    Text("\(Int((progress.fraction * 100).rounded()))%")
                        .font(.callout.weight(.semibold).monospacedDigit())
                    Button("Cancel", action: onCancel)
                        .disabled(isCancelling)
                }
                ProgressView(value: min(max(progress.fraction, 0.0), 1.0), total: 1.0)
                    .progressViewStyle(.linear)
            }
        }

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
    }
}
