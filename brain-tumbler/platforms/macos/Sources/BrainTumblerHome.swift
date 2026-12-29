import AppKit
import Darwin
import SwiftUI

/// What the front page shows while the game starts or runs. The big buttons are locked meanwhile.
struct HomeGameState: Equatable {
    let multiplayer: Bool
    let playing: Bool
    let status: String
}

/// What the player can do next, on the front page's status bar
struct HomeAction {
    let title: String
    let perform: () -> Void
}

/// Finds the running game: the original Mac version, also when multiplayer started it, or the Recomp build
enum GameProcess {
    private static func pids() -> [pid_t] {
        let names: Set<String> = ["Psychonauts", RecompBuilder.cachedBinaryURL().lastPathComponent]
        var all = [pid_t](repeating: 0, count: 8192)
        let count = Int(proc_listallpids(&all, Int32(all.count * MemoryLayout<pid_t>.size)))
        guard count > 0 else { return [] }
        return all.prefix(count).filter { pid in
            var path = [CChar](repeating: 0, count: 4096)
            guard pid > 0, proc_pidpath(pid, &path, UInt32(path.count)) > 0 else { return false }
            return names.contains(URL(fileURLWithPath: String(cString: path)).lastPathComponent)
        }
    }

    static func isRunning() -> Bool { !pids().isEmpty }

    /// Whether it's a finished start with its own Dock icon, so its window is up
    static func hasOpened() -> Bool {
        pids().contains { pid in
            guard let app = NSRunningApplication(processIdentifier: pid) else { return false }
            return app.isFinishedLaunching && app.activationPolicy == .regular
        }
    }
}

/// The navy banner at the top of the front page and of Settings, with that page's buttons on the right
struct LauncherBanner<Trailing: View>: View {
    let version: String
    let subtitle: String
    @ViewBuilder let trailing: () -> Trailing

    var body: some View {
        HStack(spacing: 16) {
            if let appIcon = NSApp.applicationIconImage {
                Image(nsImage: appIcon)
                    .resizable()
                    .aspectRatio(contentMode: .fit)
                    .frame(width: 56, height: 56)
            }
            VStack(alignment: .leading, spacing: 2) {
                Text("PSYCHONAUTS (2005)")
                    .font(.caption)
                HStack(spacing: 8) {
                    Text("Brain Tumbler")
                        .font(.title2.weight(.bold))
                    StatusPill(text: "v\(version)", tint: .orange)
                }
                Text(subtitle)
                    .font(.subheadline)
                    .lineLimit(1)
            }
            Spacer(minLength: 12)
            trailing()
        }
        .foregroundStyle(.white)
        .padding(.horizontal, 20)
        .padding(.vertical, 12)
        .background {
            RoundedRectangle(cornerRadius: 10, style: .continuous)
                .fill(LinearGradient(
                    colors: [Color.accentColor.opacity(0.3), .clear],
                    startPoint: .leading,
                    endPoint: .trailing
                ))
                .background(Color(white: 0.06), in: RoundedRectangle(cornerRadius: 10, style: .continuous))
        }
        .environment(\.colorScheme, .dark)
        .padding(12)
    }
}

/// The front page's one main button
private struct HomeLaunchButton: View {
    let enabled: Bool
    let game: HomeGameState?
    let action: () -> Void
    @State private var isHovering = false

    private var title: String {
        guard let game else { return "Launch" }
        return game.playing ? "Running" : "Starting…"
    }

    var body: some View {
        Button(action: action) {
            HStack(spacing: 16) {
                if game?.playing == false {
                    ProgressView()
                        .controlSize(.small)
                        .environment(\.colorScheme, .dark)
                        .frame(width: 26)
                } else {
                    Image(systemName: "play.fill")
                        .font(.system(size: 22, weight: .bold))
                        .frame(width: 26)
                }
                VStack(alignment: .leading, spacing: 2) {
                    Text(title)
                        .font(.system(size: 24, weight: .bold))
                    Text("Play single player, multiplayer or the museum")
                        .font(.system(size: 13))
                        .opacity(0.9)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            .foregroundStyle(.white)
            .padding(.horizontal, 24)
            .padding(.vertical, 18)
            .frame(maxWidth: .infinity)
            .background(
                Color.accentColor.opacity(isHovering && game == nil ? 0.88 : 1),
                in: RoundedRectangle(cornerRadius: 10, style: .continuous)
            )
            .opacity(enabled || game != nil ? 1 : 0.72)
        }
        .buttonStyle(PlayButtonPressStyle())
        .keyboardShortcut(.defaultAction)
        .disabled(game != nil)
        .accessibilityLabel("\(title). Play single player, multiplayer or the museum")
        .accessibilityIdentifier("Launch")
        .onHover { isHovering = $0 }
    }
}

/// A row that does something or opens a page, laid out like a row in Settings
private struct HomeRow<Trailing: View>: View {
    let title: String
    let subtitle: String
    let icon: String
    let action: () -> Void
    @ViewBuilder let trailing: () -> Trailing

    var body: some View {
        Button(action: action) {
            HStack(spacing: 12) {
                Image(systemName: icon)
                    .font(.system(size: 16))
                    .frame(width: 24)
                VStack(alignment: .leading, spacing: 2) {
                    Text(title)
                    Text(subtitle)
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
                Spacer(minLength: 12)
                trailing()
            }
            .padding(.vertical, 3)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityIdentifier(title)
    }
}

/// The front page. It's built from the same banner, grouped rows and buttons as Settings.
struct BrainTumblerHomeView: View {
    let version: String
    let multiBadge: String
    let menu: AnyView
    let statusReady: Bool
    let statusTitle: String
    let statusSubtitle: String
    /// How much of a Recomp build is done, while there's one
    let buildProgress: Double?
    let canCancelBuild: Bool
    let onCancelBuild: () -> Void
    let statusAction: HomeAction?
    let canPlayMulti: Bool
    let canJoinGame: Bool
    let game: HomeGameState?
    let update: ReleaseUpdate?
    let isUpdating: Bool
    let updateError: String?
    let onUpdate: () -> Void
    let onMultiplayer: () -> Void
    let onJoinGame: () -> Void
    let onHostGame: () -> Void
    let onOpenSettings: () -> Void
    let onChooseGame: () -> Void

    private func updateNotice(_ upd: ReleaseUpdate) -> some View {
        HStack(spacing: 12) {
            Image(systemName: "arrow.down.circle.fill")
                .font(.title3)
                .foregroundStyle(Color.accentColor)
            VStack(alignment: .leading, spacing: 2) {
                Text(isUpdating ? "Downloading Brain Tumbler \(upd.tag)…" : "Brain Tumbler \(upd.label) is available")
                    .font(.subheadline.weight(.medium))
                if let updateError, !isUpdating {
                    Text("The update wasn't installed. \(updateError)")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .lineLimit(2)
                }
            }
            Spacer(minLength: 12)
            if upd.canSelfInstall {
                if let url = URL(string: upd.htmlURL) {
                    Link("What's New", destination: url)
                }
                Button(isUpdating ? "Updating…" : (updateError == nil ? "Update Now" : "Retry"), action: onUpdate)
                    .buttonStyle(.borderedProminent)
                    .disabled(isUpdating)
                    .accessibilityIdentifier("Update Now")
            } else if let url = URL(string: upd.htmlURL) {
                Link("View Release", destination: url)
            }
        }
        .padding(.vertical, 2)
    }

    private var chevron: some View {
        Image(systemName: "chevron.right")
            .font(.caption.weight(.semibold))
            .foregroundStyle(.secondary)
    }

    private var statusRow: some View {
        HStack(spacing: 12) {
            if buildProgress != nil {
                ProgressView()
                    .controlSize(.small)
            } else {
                Circle()
                    .fill(statusReady ? Color.green : Color.orange)
                    .frame(width: 8, height: 8)
            }
            VStack(alignment: .leading, spacing: 2) {
                Text(game?.status ?? statusTitle)
                    .font(.subheadline.weight(.semibold))
                if let buildProgress {
                    ProgressView(value: buildProgress)
                        .progressViewStyle(.linear)
                        .accessibilityLabel("Building Recomp")
                }
                Text(statusSubtitle)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .lineLimit(2)
                    .fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 12)
            if buildProgress != nil {
                Button("Cancel", action: onCancelBuild)
                    .disabled(!canCancelBuild)
                    .accessibilityIdentifier("Cancel Build")
            } else if let statusAction {
                Button(statusAction.title, action: statusAction.perform)
                    .buttonStyle(.borderedProminent)
                    .accessibilityIdentifier(statusAction.title)
            }
            Button("Choose Game", action: onChooseGame)
                .accessibilityIdentifier("Choose Game")
        }
        .padding(.vertical, 3)
    }

    var body: some View {
        VStack(spacing: 0) {
            LauncherBanner(version: version, subtitle: "Launcher and multiplayer for Psychonauts") {
                menu
            }
            Form {
                if let update {
                    Section { updateNotice(update) }
                }
                Section {
                    HomeLaunchButton(enabled: canPlayMulti, game: game, action: onMultiplayer)
                }
                Section {
                    HomeRow(title: "Join a Game", subtitle: "Find a room online or on your network",
                            icon: "person.2", action: onJoinGame) {
                        StatusPill(text: multiBadge, tint: .secondary)
                    }
                    .disabled(!canJoinGame || game != nil)
                    HomeRow(title: "Host a Game", subtitle: "Set up your room, then start it",
                            icon: "network", action: onHostGame) { chevron }
                        .disabled(game != nil)
                    HomeRow(title: "Settings", subtitle: "Display, controls, gameplay and fixes",
                            icon: "slider.horizontal.3", action: onOpenSettings) { chevron }
                }
                Section { statusRow }
            }
            .formStyle(.grouped)
            .frame(maxWidth: 680)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Color(nsColor: .windowBackgroundColor).ignoresSafeArea())
    }
}
