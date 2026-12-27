import AppKit
import SwiftUI

/// Choose Your Game: Recomp or the original Mac version, with the recommended one for this Mac first.
/// This is also where Recomp is set up when the launcher can't find a Windows copy by itself.
struct BrainTumblerGameChooserView: View {
    @Binding var engineKind: RecompEngineKind
    @Binding var originalGameDir: String
    let originalValid: Bool
    /// Why Multiplayer sent the player here
    let multiplayerNeedsOriginal: Bool
    @Binding var windowsGameDir: String
    let recompReadiness: RecompReadiness
    let recompStatus: RecompStatus
    let recompAction: HomeAction?
    let isBuildingRecomp: Bool
    let recompBuildProgress: RecompBuildProgress
    let recompBuildLog: String
    let isCancellingRecomp: Bool
    let hasRecompBuildCache: Bool
    let hasEarlierRecompWork: Bool
    let onChooseOriginal: () -> Void
    let onChooseWindowsOrGog: () -> Void
    let onCancelRecomp: () -> Void
    let onClearRecompCache: () -> Void
    let onStartFreshRecomp: (Bool) -> Void
    let onBack: () -> Void
    @State private var showDetails = false

    static let gogLibrary = URL(string: "https://www.gog.com/account")!

    private var recommended: RecompEngineKind {
        .recommended(appleSilicon: RecompBuilder.isAppleSiliconHost)
    }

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

                    VStack(alignment: .leading, spacing: 2) {
                        Text("Choose Your Game")
                            .font(.system(size: 22, weight: .bold, design: .rounded))
                            .foregroundStyle(Self.textPrimary)
                        Text("Pick what Single Player starts. Each version keeps its own saves.")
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
                        if recommended == .recomp {
                            recompCard
                            originalCard
                        } else {
                            originalCard
                            recompCard
                        }
                    }
                    .padding(.horizontal, 32)
                    .padding(.bottom, 28)
                }
            }
            .frame(maxWidth: 920)
        }
        .environment(\.colorScheme, .dark)
    }

    private func card(
        _ kind: RecompEngineKind, pill: (String, Color)?, detail: String, @ViewBuilder content: () -> some View
    ) -> some View {
        let selected = engineKind == kind
        return VStack(alignment: .leading, spacing: 14) {
            HStack(alignment: .top) {
                VStack(alignment: .leading, spacing: 4) {
                    HStack(spacing: 8) {
                        Text(kind.title)
                            .font(.system(size: 17, weight: .bold))
                            .foregroundStyle(Self.textPrimary)
                        if kind == recommended {
                            StatusPill(text: "Recommended", tint: Self.goldAccent)
                        }
                        if let pill {
                            StatusPill(text: pill.0, tint: pill.1)
                        }
                    }
                    Text(detail)
                        .font(.system(size: 13))
                        .foregroundStyle(Self.textSecondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 16)
                if selected {
                    Label("Selected", systemImage: "checkmark.circle.fill")
                        .font(.system(size: 13, weight: .semibold))
                        .foregroundStyle(Self.goldAccent)
                } else {
                    Button("Use This Version") { engineKind = kind }
                        .accessibilityLabel("Use \(kind.title)")
                        .accessibilityIdentifier("Use \(kind.title)")
                }
            }
            content()
        }
        .foregroundStyle(Self.textPrimary)
        .padding(20)
        .background(Self.surfaceCard, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: 16, style: .continuous)
                .stroke(selected ? Self.goldAccent : Color.white.opacity(0.11), lineWidth: selected ? 2 : 1)
        )
    }

    private var originalCard: some View {
        card(
            .original,
            pill: originalValid ? ("Found", .green) : nil,
            detail: RecompBuilder.isAppleSiliconHost
                ? "Your own Psychonauts.app. It was made for Intel Macs, so it runs through Rosetta here. Multiplayer uses this version."
                : "Your own Psychonauts.app, made for Intel Macs like this one. Multiplayer uses this version."
        ) {
            if multiplayerNeedsOriginal && !originalValid {
                Label("To play multiplayer, choose your Psychonauts.app here.", systemImage: "person.2.fill")
                    .font(.callout.weight(.semibold))
                    .foregroundStyle(Self.goldAccent)
            }
            HStack(spacing: 10) {
                TextField("Psychonauts.app or its folder", text: $originalGameDir)
                    .textFieldStyle(.roundedBorder)
                Button("Choose…", action: onChooseOriginal)
                    .accessibilityIdentifier("Choose Original")
            }
        }
    }

    private var recompCard: some View {
        card(
            .recomp,
            pill: recompReadiness.canLaunch ? ("Built", .green) : nil,
            detail: RecompBuilder.isAppleSiliconHost
                ? "Psychonauts rebuilt for Apple Silicon, on this Mac, from your own Windows copy. Single player only for now."
                : "Psychonauts rebuilt on this Mac from your own Windows copy. Try it if the original has graphics problems. Single player only for now."
        ) {
            if isBuildingRecomp {
                RecompBuildProgressRow(
                    progress: recompBuildProgress, isCancelling: isCancellingRecomp, onCancel: onCancelRecomp)
            } else if !recompReadiness.canLaunch && needsWindowsCopy {
                setupSteps
            } else {
                RecompStatusRow(status: recompStatus, action: recompAction)
            }

            HStack(spacing: 10) {
                TextField("GOG installer, or folder with Psychonauts.exe", text: $windowsGameDir)
                    .textFieldStyle(.roundedBorder)
                    .disabled(isBuildingRecomp)
                if recompReadiness.canLaunch || !needsWindowsCopy {
                    Button("Choose…", action: onChooseWindowsOrGog)
                        .disabled(isBuildingRecomp)
                }
            }

            if !recompBuildLog.isEmpty || hasRecompBuildCache || hasEarlierRecompWork {
                DisclosureGroup("Build Log and Cleanup", isExpanded: $showDetails) {
                    VStack(alignment: .leading, spacing: 12) {
                        RecompBuildDetails(
                            isBuilding: isBuildingRecomp,
                            log: recompBuildLog,
                            hasBuildCache: hasRecompBuildCache,
                            hasEarlierWork: hasEarlierRecompWork,
                            canBuild: recompReadiness.canBuild,
                            onClearCache: onClearRecompCache,
                            onStartFresh: onStartFreshRecomp
                        )
                    }
                    .padding(.top, 8)
                }
                .foregroundStyle(Self.textSecondary)
            }
        }
    }

    private var needsWindowsCopy: Bool {
        switch recompReadiness.step {
        case .needsCopy, .notFound, .wrongVersion, .missingParts: return true
        case .ready, .updateAvailable, .readyToBuild, .needsTools: return false
        }
    }

    private var setupSteps: some View {
        VStack(alignment: .leading, spacing: 10) {
            RecompStatusRow(status: recompStatus, action: nil)
            VStack(alignment: .leading, spacing: 6) {
                Text("**GOG:** in your library, open Psychonauts and download the offline installer for **Windows**. It's one .exe and two .bin files. Keep them in Downloads and the build starts by itself when you come back.")
                Text("**Steam:** copy the Psychonauts folder over from a Windows PC, then choose it here.")
            }
            .font(.system(size: 13))
            .foregroundStyle(Self.textSecondary)
            .fixedSize(horizontal: false, vertical: true)
            HStack(spacing: 14) {
                Button("Choose Installer or Folder…", action: onChooseWindowsOrGog)
                    .buttonStyle(.borderedProminent)
                    .accessibilityIdentifier("Choose Installer or Folder")
                Link("Open GOG Library", destination: Self.gogLibrary)
            }
        }
    }
}
