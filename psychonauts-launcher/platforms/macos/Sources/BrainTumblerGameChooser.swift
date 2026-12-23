import AppKit
import SwiftUI

/// Dedicated first-class "Choose Your Game" view for Brain Tumbler on macOS.
/// Lets the player pick between their native macOS Psychonauts.app and the locally built
/// Apple Silicon Recomp (Metal) engine from either a Windows Steam/GOG folder or GOG offline
/// backup installer parts (setup_psychonauts_*.exe + -1.bin + -2.bin).
struct BrainTumblerGameChooserView: View {
    @Binding var engineKind: RecompEngineKind
    @Binding var nativeGameDir: String
    let nativeValid: Bool
    @Binding var windowsGameDir: String
    let recompReadiness: RecompReadiness
    let isBuildingRecomp: Bool
    let recompBuildProgress: RecompBuildProgress
    let recompBuildLog: String
    let recompStatusIcon: String
    let recompStatusColor: Color
    let recompStatusText: String
    let onChooseNative: () -> Void
    let onChooseWindowsOrGog: () -> Void
    let onBuildRecomp: () -> Void
    let onBack: () -> Void

    private static let bgTop = Color(red: 0x0f / 255.0, green: 0x17 / 255.0, blue: 0x2a / 255.0)
    private static let bgBottom = Color(red: 0x13 / 255.0, green: 0x24 / 255.0, blue: 0x38 / 255.0)
    private static let surfaceCard = Color(red: 0x1a / 255.0, green: 0x26 / 255.0, blue: 0x3b / 255.0)
    private static let surfaceBtn = Color(red: 0x24 / 255.0, green: 0x33 / 255.0, blue: 0x4d / 255.0)
    private static let goldAccent = Color(red: 0xf5 / 255.0, green: 0xbe / 255.0, blue: 0x41 / 255.0)
    private static let textPrimary = Color(red: 0xf5 / 255.0, green: 0xf7 / 255.0, blue: 0xfb / 255.0)
    private static let textSecondary = Color(red: 0xb6 / 255.0, green: 0xc4 / 255.0, blue: 0xd8 / 255.0)

    var body: some View {
        ZStack {
            LinearGradient(colors: [Self.bgTop, Self.bgBottom], startPoint: .topLeading, endPoint: .bottomTrailing)
                .ignoresSafeArea()

            VStack(spacing: 0) {
                HStack(spacing: 14) {
                    Button(action: onBack) {
                        Label("Back", systemImage: "chevron.left")
                            .font(.system(size: 14, weight: .semibold))
                            .foregroundStyle(Self.textPrimary)
                            .padding(.horizontal, 14)
                            .frame(height: 36)
                            .background(Self.surfaceCard, in: RoundedRectangle(cornerRadius: 9, style: .continuous))
                            .overlay(
                                RoundedRectangle(cornerRadius: 9, style: .continuous)
                                    .stroke(Color.white.opacity(0.11), lineWidth: 1)
                            )
                    }
                    .buttonStyle(.plain)
                    .disabled(isBuildingRecomp)

                    VStack(alignment: .leading, spacing: 2) {
                        Text("Choose Your Game")
                            .font(.system(size: 22, weight: .bold, design: .rounded))
                            .foregroundStyle(Self.textPrimary)
                        Text("Pick your macOS app copy or build the native Apple Silicon (Metal) engine from Windows or GOG offline installers.")
                            .font(.system(size: 13))
                            .foregroundStyle(Self.textSecondary)
                    }
                    Spacer()
                }
                .padding(.horizontal, 32)
                .padding(.top, 24)
                .padding(.bottom, 16)

                ScrollView {
                    VStack(spacing: 16) {
                        nativeCard
                        recompCard
                    }
                    .padding(.horizontal, 32)
                    .padding(.bottom, 28)
                }
            }
            .frame(maxWidth: 920)
        }
        .environment(\.colorScheme, .dark)
    }

    private var nativeCard: some View {
        let selected = engineKind == .native
        return VStack(alignment: .leading, spacing: 12) {
            HStack {
                VStack(alignment: .leading, spacing: 3) {
                    HStack(spacing: 8) {
                        Text("Native macOS App")
                            .font(.system(size: 17, weight: .bold))
                            .foregroundStyle(Self.textPrimary)
                        if nativeValid {
                            StatusPill(text: "Found", tint: .green)
                        }
                    }
                    Text("Uses your installed Psychonauts.app with Enhanced Graphics, fixes, and PsyCoopDX Multiplayer.")
                        .font(.system(size: 13))
                        .foregroundStyle(Self.textSecondary)
                }
                Spacer()
                Button(selected ? "Selected" : "Use Native") {
                    engineKind = .native
                }
                .buttonStyle(.borderedProminent)
                .tint(selected ? Self.goldAccent : .gray)
                .disabled(isBuildingRecomp)
            }

            HStack(spacing: 10) {
                TextField("Path to Psychonauts.app or install folder", text: $nativeGameDir)
                    .textFieldStyle(.roundedBorder)
                    .disabled(isBuildingRecomp)
                Button("Browse…", action: onChooseNative)
                    .disabled(isBuildingRecomp)
            }
        }
        .padding(20)
        .background(Self.surfaceCard, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: 16, style: .continuous)
                .stroke(selected ? Self.goldAccent : Color.white.opacity(0.11), lineWidth: selected ? 2 : 1)
        )
    }

    private var recompCard: some View {
        let selected = engineKind == .recomp
        return VStack(alignment: .leading, spacing: 14) {
            HStack {
                VStack(alignment: .leading, spacing: 3) {
                    HStack(spacing: 8) {
                        Text("Apple Silicon Recomp (Metal)")
                            .font(.system(size: 17, weight: .bold))
                            .foregroundStyle(Self.textPrimary)
                        StatusPill(
                            text: recompReadiness.canLaunch ? "Ready" : "Local Build",
                            tint: recompReadiness.canLaunch ? .green : .orange
                        )
                    }
                    Text("Compiles a native arm64 Metal build from your Windows Steam/GOG folder or GOG offline backup installers (setup_psychonauts_*.exe + -1.bin + -2.bin).")
                        .font(.system(size: 13))
                        .foregroundStyle(Self.textSecondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
                Spacer()
                Button(selected ? "Selected" : "Use Recomp") {
                    engineKind = .recomp
                }
                .buttonStyle(.borderedProminent)
                .tint(selected ? Self.goldAccent : .gray)
                .disabled(isBuildingRecomp)
            }

            HStack(spacing: 10) {
                TextField("Windows Steam/GOG folder or GOG setup_psychonauts_*.exe", text: $windowsGameDir)
                    .textFieldStyle(.roundedBorder)
                    .disabled(isBuildingRecomp)
                Button("Choose Folder or GOG Installer…", action: onChooseWindowsOrGog)
                    .disabled(isBuildingRecomp)
            }

            HStack(spacing: 10) {
                Image(systemName: recompStatusIcon)
                    .foregroundStyle(recompStatusColor)
                Text(recompStatusText)
                    .font(.system(size: 12.5))
                    .foregroundStyle(Self.textSecondary)
                    .fixedSize(horizontal: false, vertical: true)
                Spacer()
                Button(recompReadiness.hasCachedBinary ? "Rebuild Apple Silicon" : "Build Apple Silicon Version", action: onBuildRecomp)
                    .buttonStyle(.borderedProminent)
                    .disabled(isBuildingRecomp || !recompReadiness.canBuild)
            }

            if isBuildingRecomp {
                VStack(alignment: .leading, spacing: 6) {
                    HStack {
                        Text(recompBuildProgress.stage.isEmpty ? "Building Apple Silicon version…" : recompBuildProgress.stage)
                            .font(.system(size: 12, weight: .medium))
                            .foregroundStyle(Self.textPrimary)
                        Spacer()
                        Text("\(Int((recompBuildProgress.fraction * 100).rounded()))%")
                            .font(.system(size: 12, weight: .semibold).monospacedDigit())
                            .foregroundStyle(Self.goldAccent)
                    }
                    ProgressView(value: min(max(recompBuildProgress.fraction, 0.0), 1.0), total: 1.0)
                        .progressViewStyle(.linear)
                        .tint(Self.goldAccent)
                }
            }

            if !recompBuildLog.isEmpty {
                ScrollView {
                    Text(verbatim: recompBuildLog)
                        .font(.system(size: 11, design: .monospaced))
                        .foregroundStyle(Self.textPrimary.opacity(0.9))
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .textSelection(.enabled)
                }
                .frame(height: 150)
                .padding(10)
                .background(Color.black.opacity(0.35), in: RoundedRectangle(cornerRadius: 8, style: .continuous))
            }
        }
        .padding(20)
        .background(Self.surfaceCard, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: 16, style: .continuous)
                .stroke(selected ? Self.goldAccent : Color.white.opacity(0.11), lineWidth: selected ? 2 : 1)
        )
    }
}
