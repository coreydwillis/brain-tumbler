import AppKit
import SwiftUI

/// Raz's iconic single goggles glyph.
struct SingleGogglesIcon: View {
    let color: Color

    var body: some View {
        Canvas { ctx, size in
            let s = min(size.width / 240.0, size.height / 120.0)
            let stroke = StrokeStyle(lineWidth: 9 * s, lineCap: .butt, lineJoin: .miter)
            let thin = StrokeStyle(lineWidth: 6 * s, lineCap: .round)

            var straps = Path()
            straps.move(to: CGPoint(x: 4 * s, y: 60 * s))
            straps.addLine(to: CGPoint(x: 26 * s, y: 60 * s))
            straps.move(to: CGPoint(x: 130 * s, y: 60 * s))
            straps.addLine(to: CGPoint(x: 152 * s, y: 60 * s))
            ctx.stroke(straps, with: .color(color), style: stroke)

            let leftLens = Path(ellipseIn: CGRect(x: 25 * s, y: 35 * s, width: 50 * s, height: 50 * s))
            let rightLens = Path(ellipseIn: CGRect(x: 81 * s, y: 35 * s, width: 50 * s, height: 50 * s))
            ctx.stroke(leftLens, with: .color(color), style: stroke)
            ctx.stroke(rightLens, with: .color(color), style: stroke)

            var glare = Path()
            glare.addArc(center: CGPoint(x: 50 * s, y: 57 * s), radius: 14 * s, startAngle: .degrees(200), endAngle: .degrees(260), clockwise: false)
            glare.move(to: CGPoint(x: 94 * s, y: 52 * s))
            glare.addArc(center: CGPoint(x: 106 * s, y: 57 * s), radius: 14 * s, startAngle: .degrees(200), endAngle: .degrees(260), clockwise: false)
            ctx.stroke(glare, with: .color(color), style: thin)
        }
        .frame(width: 170, height: 84)
    }
}

/// Three goggles glyph for Multiplayer.
struct MultiGogglesIcon: View {
    let color: Color

    var body: some View {
        Canvas { ctx, size in
            let s = min(size.width / 330.0, size.height / 120.0)
            let stroke = StrokeStyle(lineWidth: 9 * s, lineCap: .butt, lineJoin: .miter)

            func drawPair(cx1: CGFloat, cx2: CGFloat, cy: CGFloat, leftStrap: CGFloat, rightStrap: CGFloat) {
                var straps = Path()
                straps.move(to: CGPoint(x: leftStrap * s, y: cy * s))
                straps.addLine(to: CGPoint(x: (leftStrap + 18) * s, y: cy * s))
                straps.move(to: CGPoint(x: rightStrap * s, y: cy * s))
                straps.addLine(to: CGPoint(x: (rightStrap + 18) * s, y: cy * s))
                ctx.stroke(straps, with: .color(color), style: stroke)

                let r: CGFloat = 22 * s
                let p1 = Path(ellipseIn: CGRect(x: cx1 * s - r, y: cy * s - r, width: r * 2, height: r * 2))
                let p2 = Path(ellipseIn: CGRect(x: cx2 * s - r, y: cy * s - r, width: r * 2, height: r * 2))
                ctx.stroke(p1, with: .color(color), style: stroke)
                ctx.stroke(p2, with: .color(color), style: stroke)
            }

            drawPair(cx1: 46, cx2: 94, cy: 38, leftStrap: 4, rightStrap: 118)
            drawPair(cx1: 218, cx2: 266, cy: 38, leftStrap: 176, rightStrap: 290)
            drawPair(cx1: 132, cx2: 180, cy: 90, leftStrap: 90, rightStrap: 204)
        }
        .frame(width: 234, height: 84)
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
    let action: () -> Void
    @ViewBuilder let icon: () -> Icon

    @State private var isHovering = false

    var body: some View {
        Button(action: action) {
            VStack(alignment: .leading, spacing: 18) {
                HStack(alignment: .top) {
                    icon()
                    Spacer()
                    Text(badge)
                        .font(.system(size: 11, weight: .semibold))
                        .foregroundStyle(ink.opacity(0.88))
                        .padding(.horizontal, 10)
                        .padding(.vertical, 5)
                        .background(ink.opacity(0.12), in: Capsule())
                }
                Spacer(minLength: 10)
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
            .opacity(enabled ? 1.0 : 0.72)
            .scaleEffect(isHovering ? 1.012 : 1.0)
            .animation(.easeOut(duration: 0.14), value: isHovering)
        }
        .buttonStyle(.plain)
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
    let canPlaySingle: Bool
    let canPlayMulti: Bool
    let onSinglePlayer: () -> Void
    let onMultiplayer: () -> Void
    let onOpenSettings: () -> Void
    let onChooseGame: () -> Void

    private static let bgTop = Color(red: 0x0f / 255.0, green: 0x17 / 255.0, blue: 0x2a / 255.0)
    private static let bgBottom = Color(red: 0x13 / 255.0, green: 0x24 / 255.0, blue: 0x38 / 255.0)
    private static let surfaceCard = Color(red: 0x1a / 255.0, green: 0x26 / 255.0, blue: 0x3b / 255.0)
    private static let surfaceBtn = Color(red: 0x24 / 255.0, green: 0x33 / 255.0, blue: 0x4d / 255.0)
    private static let hairline = Color.white.opacity(0.11)
    private static let goldTop = Color(red: 0xf7 / 255.0, green: 0xc8 / 255.0, blue: 0x4c / 255.0)
    private static let goldBottom = Color(red: 0xe0 / 255.0, green: 0x99 / 255.0, blue: 0x1d / 255.0)
    private static let goldInk = Color(red: 0x1a / 255.0, green: 0x12 / 255.0, blue: 0x04 / 255.0)
    private static let cyanTop = Color(red: 0x62 / 255.0, green: 0xd6 / 255.0, blue: 0xe8 / 255.0)
    private static let cyanBottom = Color(red: 0x2b / 255.0, green: 0x9f / 255.0, blue: 0xb8 / 255.0)
    private static let cyanInk = Color(red: 0x05 / 255.0, green: 0x19 / 255.0, blue: 0x1e / 255.0)
    private static let textPrimary = Color(red: 0xf5 / 255.0, green: 0xf7 / 255.0, blue: 0xfb / 255.0)
    private static let textSecondary = Color(red: 0xb6 / 255.0, green: 0xc4 / 255.0, blue: 0xd8 / 255.0)

    var body: some View {
        ZStack {
            LinearGradient(colors: [Self.bgTop, Self.bgBottom], startPoint: .topLeading, endPoint: .bottomTrailing)
                .ignoresSafeArea()

            VStack(spacing: 0) {
                HStack(spacing: 14) {
                    if let appIcon = NSApp.applicationIconImage {
                        Image(nsImage: appIcon)
                            .resizable()
                            .aspectRatio(contentMode: .fit)
                            .frame(width: 44, height: 44)
                            .shadow(color: .black.opacity(0.35), radius: 6, y: 2)
                    }
                    VStack(alignment: .leading, spacing: 2) {
                        HStack(spacing: 8) {
                            Text("Brain Tumbler")
                                .font(.system(size: 23, weight: .bold, design: .rounded))
                                .foregroundStyle(Self.textPrimary)
                            Text("v\(version)")
                                .font(.system(size: 11, weight: .semibold, design: .monospaced))
                                .foregroundStyle(Self.textSecondary)
                                .padding(.horizontal, 8)
                                .padding(.vertical, 3)
                                .background(Color.white.opacity(0.08), in: Capsule())
                        }
                        Text("Launcher and multiplayer for Psychonauts")
                            .font(.system(size: 13.5))
                            .foregroundStyle(Self.textSecondary)
                    }
                    Spacer()
                    Button(action: onOpenSettings) {
                        Label("Settings", systemImage: "slider.horizontal.3")
                            .font(.system(size: 14, weight: .semibold))
                            .foregroundStyle(Self.textPrimary)
                            .padding(.horizontal, 16)
                            .frame(height: 38)
                            .background(Self.surfaceCard, in: RoundedRectangle(cornerRadius: 10, style: .continuous))
                            .overlay(
                                RoundedRectangle(cornerRadius: 10, style: .continuous)
                                    .stroke(Self.hairline, lineWidth: 1)
                            )
                    }
                    .buttonStyle(.plain)
                }
                .padding(.horizontal, 34)
                .padding(.top, 26)
                .padding(.bottom, 18)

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
                        action: onSinglePlayer
                    ) {
                        SingleGogglesIcon(color: Self.goldInk)
                    }

                    HeroLaunchCard(
                        title: "Multiplayer",
                        subtitle: "Host or join an online co-op or party game with friends",
                        badge: multiBadge,
                        topColor: Self.cyanTop,
                        bottomColor: Self.cyanBottom,
                        ink: Self.cyanInk,
                        enabled: canPlayMulti,
                        action: onMultiplayer
                    ) {
                        MultiGogglesIcon(color: Self.cyanInk)
                    }
                }
                .padding(.horizontal, 34)

                HStack(spacing: 16) {
                    Circle()
                        .fill(statusReady ? Color.green : Color.orange)
                        .frame(width: 10, height: 10)
                        .shadow(color: (statusReady ? Color.green : Color.orange).opacity(0.6), radius: 5)

                    VStack(alignment: .leading, spacing: 2) {
                        Text(statusTitle)
                            .font(.system(size: 14.5, weight: .semibold))
                            .foregroundStyle(Self.textPrimary)
                        Text(statusSubtitle)
                            .font(.system(size: 13))
                            .foregroundStyle(Self.textSecondary)
                            .lineLimit(1)
                            .truncationMode(.middle)
                    }
                    Spacer(minLength: 12)
                    Button(action: onChooseGame) {
                        Label("Choose Game", systemImage: "folder.badge.gearshape")
                            .font(.system(size: 13.5, weight: .semibold))
                            .foregroundStyle(Self.textPrimary)
                            .padding(.horizontal, 14)
                            .frame(height: 36)
                            .background(Self.surfaceBtn, in: RoundedRectangle(cornerRadius: 9, style: .continuous))
                            .overlay(
                                RoundedRectangle(cornerRadius: 9, style: .continuous)
                                    .stroke(Self.hairline, lineWidth: 1)
                            )
                    }
                    .buttonStyle(.plain)
                }
                .padding(.horizontal, 20)
                .padding(.vertical, 15)
                .background(Self.surfaceCard, in: RoundedRectangle(cornerRadius: 14, style: .continuous))
                .overlay(
                    RoundedRectangle(cornerRadius: 14, style: .continuous)
                        .stroke(Self.hairline, lineWidth: 1)
                )
                .padding(.horizontal, 34)
                .padding(.top, 22)

                Spacer(minLength: 26)
            }
            .frame(maxWidth: 1080)
        }
        .environment(\.colorScheme, .dark)
    }
}
