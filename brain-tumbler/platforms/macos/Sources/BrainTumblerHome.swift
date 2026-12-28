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

/// Pushes the button in a little while the mouse is down
private struct PressableCardStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .scaleEffect(configuration.isPressed ? 0.98 : 1.0)
            .brightness(configuration.isPressed ? -0.06 : 0)
            .animation(.easeOut(duration: 0.08), value: configuration.isPressed)
    }
}

/// Raz's iconic single goggles glyph.
struct SingleGogglesIcon: View {
    let color: Color

    var body: some View {
        Canvas { ctx, size in
            // Bounds in logical coords: x in [4..152] (w=148), y in [35..85] (h=50)
            let s = min(size.width / 156.0, size.height / 60.0)
            let ox = (size.width - 148.0 * s) / 2.0 - 4.0 * s
            let oy = (size.height - 50.0 * s) / 2.0 - 35.0 * s
            let stroke = StrokeStyle(lineWidth: 9 * s, lineCap: .butt, lineJoin: .miter)
            let thin = StrokeStyle(lineWidth: 6 * s, lineCap: .round)

            var straps = Path()
            straps.move(to: CGPoint(x: ox + 4 * s, y: oy + 60 * s))
            straps.addLine(to: CGPoint(x: ox + 26 * s, y: oy + 60 * s))
            straps.move(to: CGPoint(x: ox + 130 * s, y: oy + 60 * s))
            straps.addLine(to: CGPoint(x: ox + 152 * s, y: oy + 60 * s))
            ctx.stroke(straps, with: .color(color), style: stroke)

            let leftLens = Path(ellipseIn: CGRect(x: ox + 25 * s, y: oy + 35 * s, width: 50 * s, height: 50 * s))
            let rightLens = Path(ellipseIn: CGRect(x: ox + 81 * s, y: oy + 35 * s, width: 50 * s, height: 50 * s))
            ctx.stroke(leftLens, with: .color(color), style: stroke)
            ctx.stroke(rightLens, with: .color(color), style: stroke)

            var glare = Path()
            glare.addArc(center: CGPoint(x: ox + 50 * s, y: oy + 57 * s), radius: 14 * s, startAngle: .degrees(200), endAngle: .degrees(260), clockwise: false)
            glare.move(to: CGPoint(x: ox + 94 * s, y: oy + 52 * s))
            glare.addArc(center: CGPoint(x: ox + 106 * s, y: oy + 57 * s), radius: 14 * s, startAngle: .degrees(200), endAngle: .degrees(260), clockwise: false)
            ctx.stroke(glare, with: .color(color), style: thin)
        }
        .frame(width: 164, height: 76)
    }
}

/// Three goggles glyph for Multiplayer.
struct MultiGogglesIcon: View {
    let color: Color

    var body: some View {
        Canvas { ctx, size in
            // Bounds in logical coords: x in [4..308] (w=304), y in [16..112] (h=96)
            let s = min(size.width / 314.0, size.height / 104.0)
            let ox = (size.width - 304.0 * s) / 2.0 - 4.0 * s
            let oy = (size.height - 96.0 * s) / 2.0 - 16.0 * s
            let stroke = StrokeStyle(lineWidth: 9 * s, lineCap: .butt, lineJoin: .miter)

            func drawPair(cx1: CGFloat, cx2: CGFloat, cy: CGFloat, leftStrap: CGFloat, rightStrap: CGFloat) {
                var straps = Path()
                straps.move(to: CGPoint(x: ox + leftStrap * s, y: oy + cy * s))
                straps.addLine(to: CGPoint(x: ox + (leftStrap + 18) * s, y: oy + cy * s))
                straps.move(to: CGPoint(x: ox + rightStrap * s, y: oy + cy * s))
                straps.addLine(to: CGPoint(x: ox + (rightStrap + 18) * s, y: oy + cy * s))
                ctx.stroke(straps, with: .color(color), style: stroke)

                let r: CGFloat = 22 * s
                let p1 = Path(ellipseIn: CGRect(x: ox + cx1 * s - r, y: oy + cy * s - r, width: r * 2, height: r * 2))
                let p2 = Path(ellipseIn: CGRect(x: ox + cx2 * s - r, y: oy + cy * s - r, width: r * 2, height: r * 2))
                ctx.stroke(p1, with: .color(color), style: stroke)
                ctx.stroke(p2, with: .color(color), style: stroke)
            }

            drawPair(cx1: 46, cx2: 94, cy: 38, leftStrap: 4, rightStrap: 118)
            drawPair(cx1: 218, cx2: 266, cy: 38, leftStrap: 176, rightStrap: 290)
            drawPair(cx1: 132, cx2: 180, cy: 90, leftStrap: 90, rightStrap: 204)
        }
        .frame(width: 244, height: 84)
    }
}

/// Tactile hero launch card with layered gradient, specular highlight, hover elevation, and mode pill.
private struct HeroLaunchCard<Icon: View>: View {
    let title: String
    let subtitle: String
    let badge: String
    let topColor: Color
    let bottomColor: Color
    let ink: Color
    let enabled: Bool
    let game: HomeGameState?
    let isMultiplayer: Bool
    let action: () -> Void
    @ViewBuilder let icon: () -> Icon

    @State private var isHovering = false

    /// This button started the game
    private var isBusy: Bool { game?.multiplayer == isMultiplayer }

    var body: some View {
        Button(action: action) {
            VStack(alignment: .leading, spacing: 14) {
                HStack {
                    Spacer()
                    HStack(spacing: 6) {
                        if isBusy, game?.playing == false {
                            ProgressView()
                                .controlSize(.mini)
                                .environment(\.colorScheme, .light)
                        }
                        Text(isBusy ? (game?.playing == true ? "Running" : "Starting…") : badge)
                    }
                        .font(.system(size: 11, weight: .semibold))
                        .foregroundStyle(ink.opacity(0.88))
                        .padding(.horizontal, 10)
                        .padding(.vertical, 5)
                        .background(ink.opacity(0.12), in: Capsule())
                }
                Spacer(minLength: 6)
                icon()
                    .frame(maxWidth: .infinity, alignment: .center)
                Spacer(minLength: 8)
                VStack(alignment: .leading, spacing: 6) {
                    Text(title)
                        .font(.system(size: 34, weight: .bold, design: .rounded))
                        .foregroundStyle(ink)
                    Text(subtitle)
                        .font(.system(size: 15, weight: .medium))
                        .foregroundStyle(ink.opacity(0.85))
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            .padding(28)
            .frame(maxWidth: .infinity, minHeight: 278, alignment: .leading)
            .background {
                RoundedRectangle(cornerRadius: 22, style: .continuous)
                    .fill(LinearGradient(colors: [topColor, bottomColor], startPoint: .topLeading, endPoint: .bottomTrailing))
                    .overlay(
                        RoundedRectangle(cornerRadius: 22, style: .continuous)
                            .strokeBorder(
                                LinearGradient(
                                    colors: [Color.white.opacity(isHovering ? 0.55 : 0.30), Color.black.opacity(0.12)],
                                    startPoint: .top,
                                    endPoint: .bottom
                                ),
                                lineWidth: 1.25
                            )
                    )
                    .shadow(color: bottomColor.opacity(isHovering ? 0.36 : 0.18), radius: isHovering ? 20 : 12, y: isHovering ? 10 : 6)
            }
            .opacity(game != nil && !isBusy ? 0.4 : (enabled ? 1.0 : 0.72))
            .scaleEffect(isHovering && game == nil ? 1.012 : 1.0)
            .animation(.easeOut(duration: 0.14), value: isHovering)
        }
        .buttonStyle(PressableCardStyle())
        .disabled(game != nil)
        .accessibilityLabel("\(title). \(subtitle). \(badge)")
        .accessibilityIdentifier(title)
        .onHover { isHovering = $0 }
    }
}

/// Polished Brain Tumbler Home screen harmonized with the navy/gold/cyan Brain Tumbler icon palette.
struct BrainTumblerHomeView: View {
    let version: String
    let singleBadge: String
    let multiBadge: String
    let statusReady: Bool
    let statusTitle: String
    let statusSubtitle: String
    /// How much of a Recomp build is done, while there's one
    let buildProgress: Double?
    let canCancelBuild: Bool
    let onCancelBuild: () -> Void
    let statusAction: HomeAction?
    let multiSubtitle: String
    let canPlaySingle: Bool
    let canPlayMulti: Bool
    let game: HomeGameState?
    let update: ReleaseUpdate?
    let isUpdating: Bool
    let updateError: String?
    let onUpdate: () -> Void
    let onSinglePlayer: () -> Void
    let onMultiplayer: () -> Void
    let onHostGame: () -> Void
    let onOpenSettings: () -> Void
    let onChooseGame: () -> Void

    private static let goldTop = Color(red: 0xf7 / 255.0, green: 0xc8 / 255.0, blue: 0x4c / 255.0)
    private static let goldBottom = Color(red: 0xe0 / 255.0, green: 0x99 / 255.0, blue: 0x1d / 255.0)
    private static let goldInk = Color(red: 0x1a / 255.0, green: 0x12 / 255.0, blue: 0x04 / 255.0)
    private static let cyanTop = Color(red: 0x62 / 255.0, green: 0xd6 / 255.0, blue: 0xe8 / 255.0)
    private static let cyanBottom = Color(red: 0x2b / 255.0, green: 0x9f / 255.0, blue: 0xb8 / 255.0)
    private static let cyanInk = Color(red: 0x05 / 255.0, green: 0x19 / 255.0, blue: 0x1e / 255.0)

    private func updateNotice(_ upd: ReleaseUpdate) -> some View {
        HStack(spacing: 14) {
            Image(systemName: "arrow.down.circle.fill")
                .font(.title2)
                .foregroundStyle(Color.accentColor)
            VStack(alignment: .leading, spacing: 2) {
                Text(isUpdating ? "Downloading Brain Tumbler \(upd.tag)…" : "Brain Tumbler \(upd.label) is available")
                    .font(.system(size: 14.5, weight: .semibold))
                if let updateError, !isUpdating {
                    Text("The update wasn't installed. \(updateError)")
                        .font(.system(size: 13))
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
                    .controlSize(.large)
                    .disabled(isUpdating)
                    .accessibilityIdentifier("Update Now")
            } else if let url = URL(string: upd.htmlURL) {
                Link("View Release", destination: url)
            }
        }
        .padding(.horizontal, 20)
        .padding(.vertical, 12)
        .background(Color.accentColor.opacity(0.12), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: 14, style: .continuous)
                .stroke(Color.accentColor.opacity(0.35), lineWidth: 1)
        )
        .padding(.horizontal, 34)
    }

    var body: some View {
        ZStack {
            Color(nsColor: .windowBackgroundColor)
                .ignoresSafeArea()

            VStack(spacing: 0) {
                HStack(spacing: 14) {
                    if let appIcon = NSApp.applicationIconImage {
                        Image(nsImage: appIcon)
                            .resizable()
                            .aspectRatio(contentMode: .fit)
                            .frame(width: 44, height: 44)
                            .shadow(color: .black.opacity(0.2), radius: 5, y: 2)
                    }
                    VStack(alignment: .leading, spacing: 2) {
                        HStack(spacing: 8) {
                            Text("Brain Tumbler")
                                .font(.system(size: 23, weight: .bold, design: .rounded))
                                .foregroundStyle(.primary)
                            Text("v\(version)")
                                .font(.system(size: 11, weight: .semibold, design: .monospaced))
                                .foregroundStyle(.secondary)
                                .padding(.horizontal, 8)
                                .padding(.vertical, 3)
                                .background(Color.primary.opacity(0.08), in: Capsule())
                        }
                        Text("Launcher and multiplayer for Psychonauts")
                            .font(.system(size: 13.5))
                            .foregroundStyle(.secondary)
                    }
                    Spacer()
                    Button("Host a Game", action: onHostGame)
                        .accessibilityIdentifier("Host a Game")
                        .buttonStyle(.bordered)
                        .controlSize(.large)
                    Button(action: onOpenSettings) {
                        Label("Settings", systemImage: "slider.horizontal.3")
                    }
                    .buttonStyle(.bordered)
                    .controlSize(.large)
                }
                .padding(.horizontal, 34)
                .padding(.top, 26)
                .padding(.bottom, 18)

                if let update {
                    updateNotice(update)
                }

                Spacer(minLength: 14)

                HStack(spacing: 22) {
                    HeroLaunchCard(
                        title: "Single Player",
                        subtitle: "Play the original story with your graphics, controls, and fixes",
                        badge: singleBadge,
                        topColor: Self.goldTop,
                        bottomColor: Self.goldBottom,
                        ink: Self.goldInk,
                        enabled: canPlaySingle,
                        game: game,
                        isMultiplayer: false,
                        action: onSinglePlayer
                    ) {
                        SingleGogglesIcon(color: Self.goldInk)
                    }

                    HeroLaunchCard(
                        title: "Multiplayer",
                        subtitle: multiSubtitle,
                        badge: multiBadge,
                        topColor: Self.cyanTop,
                        bottomColor: Self.cyanBottom,
                        ink: Self.cyanInk,
                        enabled: canPlayMulti,
                        game: game,
                        isMultiplayer: true,
                        action: onMultiplayer
                    ) {
                        MultiGogglesIcon(color: Self.cyanInk)
                    }
                }
                .padding(.horizontal, 34)

                HStack(spacing: 16) {
                    if buildProgress != nil {
                        ProgressView()
                            .controlSize(.small)
                    } else {
                        Circle()
                            .fill(statusReady ? Color.green : Color.orange)
                            .frame(width: 10, height: 10)
                    }

                    VStack(alignment: .leading, spacing: 2) {
                        Text(game?.status ?? statusTitle)
                            .font(.system(size: 14.5, weight: .semibold))
                            .foregroundStyle(.primary)
                        if let buildProgress {
                            ProgressView(value: buildProgress)
                                .progressViewStyle(.linear)
                                .accessibilityLabel("Building Recomp")
                        }
                        Text(statusSubtitle)
                            .font(.system(size: 13))
                            .foregroundStyle(.secondary)
                            .lineLimit(2)
                            .fixedSize(horizontal: false, vertical: true)
                    }
                    Spacer(minLength: 12)
                    if buildProgress != nil {
                        Button("Cancel", action: onCancelBuild)
                            .buttonStyle(.bordered)
                            .controlSize(.large)
                            .disabled(!canCancelBuild)
                            .accessibilityIdentifier("Cancel Build")
                    } else if let statusAction {
                        Button(statusAction.title, action: statusAction.perform)
                            .buttonStyle(.borderedProminent)
                            .controlSize(.large)
                            .accessibilityIdentifier(statusAction.title)
                    }
                    Button(action: onChooseGame) {
                        Label("Choose Game", systemImage: "folder.badge.gearshape")
                    }
                    .buttonStyle(.bordered)
                    .controlSize(.large)
                    .accessibilityIdentifier("Choose Game")
                }
                .padding(.horizontal, 20)
                .padding(.vertical, 15)
                .background(Color(nsColor: .controlBackgroundColor), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
                .overlay(
                    RoundedRectangle(cornerRadius: 14, style: .continuous)
                        .stroke(Color.primary.opacity(0.10), lineWidth: 1)
                )
                .padding(.horizontal, 34)
                .padding(.top, 22)

                Spacer(minLength: 26)
            }
            .frame(maxWidth: 1080)
        }
    }
}
