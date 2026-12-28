import SwiftUI

/// What the player asked to start
enum RecompPlay: Hashable {
    case story, level, multiplayer
}

/// What the launcher says before it starts an older build of Recomp. The same words as on Linux (core/recomp.py).
struct RecompUpdateOffer: Equatable {
    let text: String
    /// Nil when what the player picked needs the newer Recomp
    let playTitle: String?

    static func make(for play: RecompPlay, supportsLibrary: Bool, hasOriginal: Bool) -> RecompUpdateOffer {
        if supportsLibrary {
            return .init(text: "Brain Tumbler has a newer Recomp than the one you built.", playTitle: "Play This Build")
        }
        switch play {
        case .multiplayer where hasOriginal:
            return .init(text: "Your build is too old for multiplayer. Without a rebuild, it starts in the original game.",
                         playTitle: "Play the Original")
        case .multiplayer: return .init(text: "Your build is too old for multiplayer.", playTitle: nil)
        case .level: return .init(text: "Your build is too old for leftover levels and the museum.", playTitle: nil)
        case .story:
            return .init(text: "Your build is too old to use your gameplay options and fixes.", playTitle: "Play This Build")
        }
    }
}

/// A game that starts once the player has decided about a rebuild, or once the build is done
struct RecompUpdateRequest: Identifiable {
    let id = UUID()
    let what: RecompPlay
    let play: () -> Void
    /// Starts the game by itself after the build
    var waiting = false
}

/// The question before an older build starts, and then the progress of the new one
struct RecompUpdateView: View {
    enum Phase: Equatable {
        case ask
        case needsTools
        case building(RecompBuildProgress, cancelling: Bool)
        case failed(String)
    }

    let phase: Phase
    let offer: RecompUpdateOffer
    let onRebuild: () -> Void
    let onInstallTools: () -> Void
    let onCancelBuild: () -> Void
    let onPlay: () -> Void
    let onClose: () -> Void

    private var title: String {
        switch phase {
        case .ask, .needsTools: return "Rebuild Recomp First?"
        case .building: return "Rebuilding Recomp"
        case .failed: return "Recomp Wasn't Rebuilt"
        }
    }

    private var detail: String {
        switch phase {
        case .ask: return "\(offer.text) A rebuild takes a few minutes. The game starts when it's done."
        case .needsTools: return "\(offer.text) To rebuild it, install Apple's Command Line Tools first."
        case .building: return "The game starts when it's done."
        case .failed(let error):
            return "\(error)\(offer.playTitle == "Play This Build" ? " Your earlier build still works." : "")"
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack(alignment: .top, spacing: 14) {
                Image(systemName: "hammer.fill")
                    .font(.system(size: 26))
                    .foregroundStyle(Color.accentColor)
                    .accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 6) {
                    Text(title)
                        .font(.title3.weight(.bold))
                    Text(detail)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }

            if case .building(let progress, let cancelling) = phase {
                VStack(alignment: .leading, spacing: 6) {
                    ProgressView(value: min(max(progress.fraction, 0), 1))
                        .progressViewStyle(.linear)
                    HStack {
                        Text(cancelling ? "Cancelling…" : progress.stage)
                        Spacer()
                        Text("\(progress.percent)%").monospacedDigit()
                    }
                    .font(.callout)
                    .foregroundStyle(.secondary)
                }
            }

            HStack(spacing: 10) {
                if case .building(let progress, let cancelling) = phase {
                    Button("Cancel Build", action: onCancelBuild)
                        .disabled(cancelling || progress.fraction == 0)
                }
                Spacer()
                Button(closeTitle, action: onClose)
                    .keyboardShortcut(.cancelAction)
                    .accessibilityIdentifier(closeTitle)
                if let playTitle = offer.playTitle {
                    Button(playTitle, action: onPlay)
                        .accessibilityIdentifier(playTitle)
                }
                switch phase {
                case .ask: mainButton("Rebuild and Play", onRebuild)
                case .needsTools: mainButton("Install Tools", onInstallTools)
                case .failed: mainButton("Try Again", onRebuild)
                case .building: EmptyView()
                }
            }
        }
        .padding(22)
        .frame(width: 460)
    }

    private var closeTitle: String {
        switch phase {
        case .ask, .needsTools: return "Not Now"
        case .building: return "Hide"
        case .failed: return "Close"
        }
    }

    private func mainButton(_ title: String, _ action: @escaping () -> Void) -> some View {
        Button(title, action: action)
            .buttonStyle(.borderedProminent)
            .keyboardShortcut(.defaultAction)
            .accessibilityIdentifier(title)
    }
}
