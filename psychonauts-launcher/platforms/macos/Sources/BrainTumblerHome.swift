import SwiftUI

/// Raz's iconic single goggles glyph (drawn from the Brain Tumbler mockup SVG geometry).
struct SingleGogglesIcon: View {
    let color: Color

    var body: some View {
        Canvas { ctx, size in
            let sx = size.width / 240.0
            let sy = size.height / 120.0
            let s = min(sx, sy)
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
        .frame(width: 180, height: 90)
    }
}

/// Three goggles glyph for Multiplayer (matching the Brain Tumbler mockup SVG geometry).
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
        .frame(width: 248, height: 90)
    }
}

/// Brain Tumbler home screen matching the unified launcher design:
/// dark #1d1f24 canvas, Brain Tumbler header + Settings button, side-by-side gold Single Player
/// and cyan Multiplayer hero cards, and bottom status bar with Change Game Copy.
struct BrainTumblerHomeView: View {
    let statusTitle: String
    let statusSubtitle: String
    let canPlaySingle: Bool
    let canPlayMulti: Bool
    let onSinglePlayer: () -> Void
    let onMultiplayer: () -> Void
    let onOpenSettings: () -> Void
    let onChangeGameCopy: () -> Void

    private static let bgCanvas = Color(red: 0x1d / 255.0, green: 0x1f / 255.0, blue: 0x24 / 255.0)
    private static let cardDark = Color(red: 0x2a / 255.0, green: 0x2d / 255.0, blue: 0x35 / 255.0)
    private static let buttonDark = Color(red: 0x35 / 255.0, green: 0x39 / 255.0, blue: 0x44 / 255.0)
    private static let borderMuted = Color(red: 0x56 / 255.0, green: 0x5b / 255.0, blue: 0x68 / 255.0)
    private static let goldCard = Color(red: 0xf2 / 255.0, green: 0xb6 / 255.0, blue: 0x3a / 255.0)
    private static let goldInk = Color(red: 0x1c / 255.0, green: 0x16 / 255.0, blue: 0x08 / 255.0)
    private static let cyanCard = Color(red: 0x55 / 255.0, green: 0xc7 / 255.0, blue: 0xd9 / 255.0)
    private static let cyanInk = Color(red: 0x06 / 255.0, green: 0x19 / 255.0, blue: 0x1d / 255.0)
    private static let textPrimary = Color(red: 0xf4 / 255.0, green: 0xf4 / 255.0, blue: 0xf6 / 255.0)
    private static let textSecondary = Color(red: 0xc3 / 255.0, green: 0xc7 / 255.0, blue: 0xd1 / 255.0)

    var body: some View {
        VStack(spacing: 0) {
            HStack(alignment: .center) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Brain Tumbler")
                        .font(.system(size: 24, weight: .bold))
                        .foregroundStyle(Self.textPrimary)
                    Text("Launcher and multiplayer for Psychonauts")
                        .font(.system(size: 14))
                        .foregroundStyle(Self.textSecondary)
                }
                Spacer()
                Button(action: onOpenSettings) {
                    Text("Settings")
                        .font(.system(size: 15, weight: .medium))
                        .foregroundStyle(Self.textPrimary)
                        .padding(.horizontal, 20)
                        .frame(minHeight: 40)
                        .background(Self.cardDark, in: RoundedRectangle(cornerRadius: 8, style: .continuous))
                        .overlay(
                            RoundedRectangle(cornerRadius: 8, style: .continuous)
                                .stroke(Self.borderMuted, lineWidth: 1)
                        )
                }
                .buttonStyle(.plain)
            }
            .padding(.horizontal, 32)
            .padding(.top, 24)
            .padding(.bottom, 16)

            Spacer(minLength: 16)

            HStack(spacing: 24) {
                Button(action: onSinglePlayer) {
                    VStack(alignment: .leading, spacing: 24) {
                        SingleGogglesIcon(color: Self.goldInk)
                        Spacer(minLength: 8)
                        VStack(alignment: .leading, spacing: 8) {
                            Text("Single Player")
                                .font(.system(size: 38, weight: .bold))
                                .foregroundStyle(Self.goldInk)
                            Text("Play the original story")
                                .font(.system(size: 17))
                                .foregroundStyle(Self.goldInk.opacity(0.9))
                        }
                    }
                    .padding(30)
                    .frame(maxWidth: .infinity, minHeight: 270, alignment: .leading)
                    .background(Self.goldCard, in: RoundedRectangle(cornerRadius: 20, style: .continuous))
                    .opacity(canPlaySingle ? 1.0 : 0.72)
                }
                .buttonStyle(.plain)

                Button(action: onMultiplayer) {
                    VStack(alignment: .leading, spacing: 24) {
                        MultiGogglesIcon(color: Self.cyanInk)
                        Spacer(minLength: 8)
                        VStack(alignment: .leading, spacing: 8) {
                            Text("Multiplayer")
                                .font(.system(size: 38, weight: .bold))
                                .foregroundStyle(Self.cyanInk)
                            Text("Host or join a game with friends")
                                .font(.system(size: 17))
                                .foregroundStyle(Self.cyanInk.opacity(0.9))
                        }
                    }
                    .padding(30)
                    .frame(maxWidth: .infinity, minHeight: 270, alignment: .leading)
                    .background(Self.cyanCard, in: RoundedRectangle(cornerRadius: 20, style: .continuous))
                    .opacity(canPlayMulti ? 1.0 : 0.72)
                }
                .buttonStyle(.plain)
            }
            .padding(.horizontal, 32)

            HStack(spacing: 16) {
                VStack(alignment: .leading, spacing: 3) {
                    Text(statusTitle)
                        .font(.system(size: 15, weight: .semibold))
                        .foregroundStyle(Self.textPrimary)
                    Text(statusSubtitle)
                        .font(.system(size: 14))
                        .foregroundStyle(Self.textSecondary)
                        .lineLimit(2)
                }
                Spacer(minLength: 12)
                Button(action: onChangeGameCopy) {
                    Text("Change Game Copy")
                        .font(.system(size: 14, weight: .medium))
                        .foregroundStyle(Self.textPrimary)
                        .padding(.horizontal, 16)
                        .frame(minHeight: 40)
                        .background(Self.buttonDark, in: RoundedRectangle(cornerRadius: 8, style: .continuous))
                }
                .buttonStyle(.plain)
            }
            .padding(.horizontal, 20)
            .padding(.vertical, 16)
            .background(Self.cardDark, in: RoundedRectangle(cornerRadius: 12, style: .continuous))
            .padding(.horizontal, 32)
            .padding(.top, 24)

            Spacer(minLength: 24)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Self.bgCanvas)
        .environment(\.colorScheme, .dark)
    }
}
