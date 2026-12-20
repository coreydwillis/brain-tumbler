// Clean-room runtime character portrait extractor for psycoopdx on macOS.
// Reads official in-game character sayline head textures (textures/ui/sayline heads/*.dds)
// from the user's own locally installed Psychonauts.app WorkResource/PCLevelPackFiles/*.ppf
// archives and caches decoded PNGs in ~/Library/Caches/psycoopdx/portraits/.
//
// No copyrighted game assets are shipped or stored in the psycoopdx repository.

import Foundation
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers

public enum CharacterPortraitExtractor {
    public static let markerFileName = ".portraits_v2"

    public static var defaultCacheDirectory: URL {
        let base = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask).first
            ?? FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Caches", isDirectory: true)
        return base.appendingPathComponent("psycoopdx/portraits", isDirectory: true)
    }

    // Mapping from psycoopdx character id -> (preferred .ppf filenames, sayline .dds basename)
    public static let sources: [String: (ppfs: [String], dds: String)] = [
        "raz":          (["ASCO.ppf", "CAMA.ppf"], "raz.dds"),
        "lili":         (["ASLB.ppf", "CAMA.ppf"], "lili.dds"),
        "dogen":        (["common.ppf"], "dogen.dds"),
        "sasha":        (["ASLB.ppf", "CASA.ppf"], "sasha_sayline.dds"),
        "milla":        (["ASLB.ppf", "MIFL.ppf"], "milla.dds"),
        "ford":         (["CABH.ppf", "CAJA.ppf"], "fordjanitor_sayline.dds"),
        "oleander":     (["ASCO.ppf", "BBA1.ppf"], "coach.dds"),
        "boyd":         (["ASGR.ppf", "MMI1.ppf"], "boyd.dds"),
        "straitjacket": (["ASCO.ppf", "CAMA.ppf"], "raz.dds"),
        "bobby":        (["common.ppf"], "bobby.dds"),
        "censor":       (["BVRB.ppf", "SACU.ppf"], "censoricon.dds"),
        "sheegor":      (["ASLB.ppf", "ASUP.ppf"], "sheegor_sayline.dds"),
        "loboto":       (["common.ppf", "ASLB.ppf"], "lobato_sayline.dds"),
        "gman":         (["MMI1.ppf", "MMI2.ppf"], "gman.dds"),
        "gloria":       (["ASGR.ppf", "THMS.ppf"], "gloria.dds"),
        "fred":         (["ASCO.ppf", "WWMA.ppf"], "fred.dds"),
        "chloe":        (["common.ppf"], "chloe.dds"),
        "benny":        (["common.ppf"], "benny.dds"),
        "maloof":       (["common.ppf"], "maloof.dds"),
        "mikhail":      (["common.ppf"], "mikhail.dds"),
        "phoebe":       (["common.ppf"], "phoebe.dds"),
        "quentin":      (["common.ppf"], "quentin.dds"),
        "vernon":       (["common.ppf"], "vernon.dds"),
        "edgar":        (["ASCO.ppf", "BVES.ppf"], "edgar.dds"),
        "matador":      (["BVMA.ppf", "BVRB.ppf"], "matador.dds"),
        "cobra":        (["BVWC.ppf", "BVRB.ppf"], "cobra_sayline.dds"),
        "napoleon":     (["WWMA.ppf"], "napoleon_sayline.dds"),
        "bvraz":        (["BVES.ppf", "BVRB.ppf"], "bvraz.dds"),
        "ninjaford":    (["ASCO.ppf", "CAJA.ppf"], "fordninja_sayline.dds"),
        "chefford":     (["CALI.ppf", "CAMA.ppf"], "fordcook_sayline.dds"),
        "kidcoach":     (["MCBB.ppf", "MCTC.ppf"], "kidcoach.dds"),
        "butcher":      (["MCBB.ppf", "MCTC.ppf"], "butcher.dds"),
        "fredtshirt":   (["WWMA.ppf", "ASCO.ppf"], "fred_ww.dds"),
        "crystal":      (["common.ppf"], "crystal.dds"),
        "elton":        (["common.ppf"], "elton.dds"),
        "nils":         (["common.ppf"], "nils.dds"),
        "jt":           (["common.ppf"], "jt.dds"),
        "kitty":        (["common.ppf"], "kitty.dds"),
        "franke":       (["common.ppf"], "franke.dds"),
        "clem":         (["common.ppf"], "clem.dds"),
        "scoutford":    (["ASGR.ppf", "CABH.ppf"], "fordscout_sayline.dds"),
        "skipperford":  (["CABH.ppf"], "fordskipper_sayline.dds"),
        "tiger":        (["BVWT.ppf", "BVRB.ppf"], "tiger_sayline.dds"),
        "dragon":       (["BVWD.ppf", "BVRB.ppf"], "dragon_sayline.dds"),
        "eagle":        (["BVWE.ppf", "BVRB.ppf"], "eagle_sayline.dds"),
        "crispin":      (["ASCO.ppf", "ASUP.ppf"], "cryspen.dds"),
        "becky":        (["THMS.ppf"], "becky_sayline.dds"),
        "jasper":       (["THFB.ppf", "THMS.ppf"], "jasper_sayline.dds"),
        "phantom":      (["THCW.ppf", "THMS.ppf"], "phantom_sayline.dds"),
        "denmother":    (["MMDM.ppf", "MMI2.ppf"], "denmother.dds"),
        "squirt":       (["MMI1.ppf", "MMI2.ppf"], "rainbowsquirt_sayline.dds"),
        "kochamara":    (["LOCB.ppf", "LOMA.ppf"], "ultracoach.dds"),
        "knifethrower": (["MCTC.ppf", "MCBB.ppf"], "butchersilhouette.dds"),
        "augustus":     (["MCBB.ppf", "MCTC.ppf"], "evilrazdad.dds"),
        "demonbunny":   (["MIFL.ppf", "THFB.ppf"], "demonchildren.dds"),
        "burlycensor":  (["BVRB.ppf", "SACU.ppf"], "suicidecensoricon.dds"),
        "bulldog":      (["BVES.ppf", "BVRB.ppf"], "streetpainter_bulldog.dds"),
        "knight":       (["WWMA.ppf"], "knight_sayline.dds"),
        "milka":        (["common.ppf"], "milka.dds"),
        "chops":        (["common.ppf"], "chops.dds"),
        "elka": (["common.ppf"], "textures/icons/inventoryitems/co_brainpolaroidelka.dds"),
        "bear": (["CAGP.ppf"], "textures/characters/bear/bear.dds"),
        "cougar": (["CAGP.ppf"], "textures/characters/cougar/cougar.dds"),
        "elodio": (["BVMA.ppf"], "textures/leveltextures/bv_blackvelvetopia/bv_healthbar_bull.dds"),
        "linda": (["LLLL.ppf"], "textures/leveltextures/ll_lungfishlair/ll_healthbar_lungfish.dds"),
        "megacensor": (["SACU.ppf"], "textures/leveltextures/sa_sashabrain/sa_healthbar_megacensor.dds"),
        "squirrel": (["CAGP.ppf"], "textures/characters/squirrel/squirrel.dds"),
        "salamander": (["CAGP.ppf"], "textures/characters/salamander/salamander.dds"),
    ]

    private static let atlasCrops: [String: (x: Int, y: Int, size: Int)] = [
        "textures/icons/inventoryitems/co_brainpolaroidelka.dds": (19, 6, 100),
        "textures/characters/bear/bear.dds": (0, 181, 75),
        "textures/characters/cougar/cougar.dds": (88, 196, 60),
        "textures/leveltextures/bv_blackvelvetopia/bv_healthbar_bull.dds": (61, 6, 114),
        "textures/leveltextures/ll_lungfishlair/ll_healthbar_lungfish.dds": (61, 6, 114),
        "textures/leveltextures/sa_sashabrain/sa_healthbar_megacensor.dds": (61, 6, 114),
        "textures/characters/squirrel/squirrel.dds": (67, 174, 78),
        "textures/characters/salamander/salamander.dds": (74, 80, 48),
    ]

    private static let atlasCharacters = Set(sources.compactMap { id, source in
        atlasCrops[source.dds] == nil ? nil : id
    })


    public static func findPackfilesDirectory(gameAppURL: URL) -> URL? {
        let fm = FileManager.default
        let fastCandidates: [URL] = [
            gameAppURL.appendingPathComponent("Contents/Resources/WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/WorkResource/MacLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/WorkResource/LevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/MacOS/WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/MacOS/WorkResource/MacLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/MacOS/WorkResource/LevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/MacLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/game/WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("game/WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.deletingLastPathComponent().appendingPathComponent("WorkResource/PCLevelPackFiles", isDirectory: true),
        ]
        for cand in fastCandidates {
            if directoryHasPackfiles(cand, fm: fm) {
                return cand
            }
        }
        // Bounded recursive scan inside Psychonauts.app (and APFS clone fallback) so any macOS
        // bundle layout (Steam, GOG, Humble, MacLevelPackFiles, Resources/Data, etc.) is found.
        var scanRoots: [URL] = [gameAppURL]
        if let support = fm.urls(for: .applicationSupportDirectory, in: .userDomainMask).first {
            let cloneApp = support.appendingPathComponent("psycoopdx/Psychonauts.app", isDirectory: true)
            if fm.fileExists(atPath: cloneApp.path) && cloneApp.standardizedFileURL != gameAppURL.standardizedFileURL {
                scanRoots.append(cloneApp)
            }
        }
        for root in scanRoots {
            if let found = scanForPackfilesDirectory(under: root, maxDepth: 5, fm: fm) {
                return found
            }
        }
        return nil
    }

    private static func directoryHasPackfiles(_ dir: URL, fm: FileManager) -> Bool {
        var isDir: ObjCBool = false
        guard fm.fileExists(atPath: dir.path, isDirectory: &isDir), isDir.boolValue else {
            return false
        }
        guard let entries = try? fm.contentsOfDirectory(atPath: dir.path) else {
            return false
        }
        var ppfCount = 0
        for name in entries {
            let low = name.lowercased()
            if low == "common.ppf" || low == "cama.ppf" || low == "asco.ppf" {
                return true
            }
            if low.hasSuffix(".ppf") {
                ppfCount += 1
                if ppfCount >= 3 { return true }
            }
        }
        return false
    }

    private static func scanForPackfilesDirectory(under root: URL, maxDepth: Int, fm: FileManager) -> URL? {
        var queue: [(URL, Int)] = [(root, 0)]
        var idx = 0
        while idx < queue.count {
            let (dir, depth) = queue[idx]
            idx += 1
            if directoryHasPackfiles(dir, fm: fm) {
                return dir
            }
            if depth >= maxDepth { continue }
            guard let children = try? fm.contentsOfDirectory(
                at: dir,
                includingPropertiesForKeys: [.isDirectoryKey, .isSymbolicLinkKey],
                options: [.skipsHiddenFiles]
            ) else { continue }
            for child in children {
                let vals = try? child.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
                if vals?.isDirectory == true && vals?.isSymbolicLink != true {
                    queue.append((child, depth + 1))
                }
            }
        }
        return nil
    }

    private static func appendPortraitLog(_ line: String) {
        let fm = FileManager.default
        let logsDir = fm.homeDirectoryForCurrentUser.appendingPathComponent("Library/Logs", isDirectory: true)
        try? fm.createDirectory(at: logsDir, withIntermediateDirectories: true)
        let logURL = logsDir.appendingPathComponent("psycoopdx-launcher.log")
        let entry = "\(ISO8601DateFormatter().string(from: Date())) [portraits] \(line)\n"
        if let data = entry.data(using: .utf8) {
            if fm.fileExists(atPath: logURL.path), let handle = try? FileHandle(forWritingTo: logURL) {
                _ = try? handle.seekToEnd()
                try? handle.write(contentsOf: data)
                try? handle.close()
            } else {
                try? data.write(to: logURL)
            }
        }
    }

    public static func portraitURL(for charId: String, cacheDir: URL? = nil) -> URL? {
        let dir = cacheDir ?? defaultCacheDirectory
        let url = dir.appendingPathComponent("\(charId).png")
        return FileManager.default.fileExists(atPath: url.path) ? url : nil
    }

    public static func cachedPortraits(cacheDir: URL? = nil) -> [String: URL] {
        let dir = cacheDir ?? defaultCacheDirectory
        let fm = FileManager.default
        var out: [String: URL] = [:]
        for cid in sources.keys {
            let url = dir.appendingPathComponent("\(cid).png")
            if fm.fileExists(atPath: url.path) {
                out[cid] = url
            }
        }
        return out
    }

    public static func extractPortraits(
        gameAppURL: URL,
        cacheDir: URL? = nil,
        force: Bool = false
    ) -> [String: URL] {
        let dir = cacheDir ?? defaultCacheDirectory
        let fm = FileManager.default
        var out: [String: URL] = force ? [:] : cachedPortraits(cacheDir: dir)

        let marker = dir.appendingPathComponent(markerFileName)
        if !force && fm.fileExists(atPath: marker.path) && atlasCharacters.isSubset(of: out.keys) {
            return out
        }

        guard let packDir = findPackfilesDirectory(gameAppURL: gameAppURL) else {
            appendPortraitLog("no packfiles directory found under \(gameAppURL.path)")
            return out
        }

        do {
            try fm.createDirectory(at: dir, withIntermediateDirectories: true)
        } catch {
            return out
        }

        var ppfMap: [String: URL] = [:]
        if let entries = try? fm.contentsOfDirectory(at: packDir, includingPropertiesForKeys: nil) {
            for entry in entries where entry.pathExtension.lowercased() == "ppf" {
                ppfMap[entry.lastPathComponent.lowercased()] = entry
            }
        }
        if ppfMap.isEmpty {
            return out
        }

        var ppfToBases: [String: Set<String>] = [:]
        var baseToCids: [String: [String]] = [:]
        for (cid, entry) in sources {
            let baseLow = entry.dds.lowercased()
            let target = dir.appendingPathComponent("\(cid).png")
            if !force && fm.fileExists(atPath: target.path) {
                out[cid] = target
                continue
            }
            baseToCids[baseLow, default: []].append(cid)
            for pref in entry.ppfs {
                let key = pref.lowercased()
                if ppfMap[key] != nil {
                    ppfToBases[key, default: []].insert(baseLow)
                    break
                }
            }
        }

        var extractedPngs: [String: Data] = [:]
        for (ppfKey, bases) in ppfToBases {
            let pending = bases.filter { extractedPngs[$0] == nil }
            if pending.isEmpty { continue }
            guard let ppfURL = ppfMap[ppfKey],
                  let ppfData = try? Data(contentsOf: ppfURL, options: [.mappedIfSafe]) else {
                continue
            }
            let found = extractHeadDDS(from: ppfData, wantedBasenames: Set(pending))
            for (k, v) in found {
                extractedPngs[k] = v
            }
        }

        // Fallback sweep across remaining .ppf archives if any sayline textures were not in preferred files
        let stillMissing = Set(baseToCids.keys).subtracting(extractedPngs.keys)
        if !stillMissing.isEmpty {
            for (ppfKey, ppfURL) in ppfMap where ppfToBases[ppfKey] == nil {
                let remaining = stillMissing.subtracting(extractedPngs.keys)
                if remaining.isEmpty { break }
                guard let ppfData = try? Data(contentsOf: ppfURL, options: [.mappedIfSafe]) else {
                    continue
                }
                let found = extractHeadDDS(from: ppfData, wantedBasenames: remaining)
                for (k, v) in found {
                    extractedPngs[k] = v
                }
            }
        }

        for (baseLow, pngData) in extractedPngs {
            guard let cids = baseToCids[baseLow] else { continue }
            for cid in cids {
                let target = dir.appendingPathComponent("\(cid).png")
                let tmp = dir.appendingPathComponent(".\(cid).\(ProcessInfo.processInfo.processIdentifier).tmp")
                do {
                    try pngData.write(to: tmp, options: .atomic)
                    if fm.fileExists(atPath: target.path) {
                        try fm.removeItem(at: target)
                    }
                    try fm.moveItem(at: tmp, to: target)
                    out[cid] = target
                } catch {
                    try? fm.removeItem(at: tmp)
                }
            }
        }

        if atlasCharacters.isSubset(of: out.keys) {
            try? "ok\n".data(using: .utf8)?.write(to: marker, options: .atomic)
        }
        appendPortraitLog("packDir=\(packDir.path) ppfs=\(ppfMap.count) extracted=\(out.count)")
        return out
    }

    // MARK: - TPAK & DDS Decoding

    public static func extractHeadDDS(from ppfData: Data, wantedBasenames: Set<String>) -> [String: Data] {
        var results: [String: Data] = [:]
        if wantedBasenames.isEmpty || ppfData.count < 64 {
            return results
        }

        let mpakMarker = Data("MPAK".utf8)
        let tpakEnd: Int
        if let mpakRange = ppfData.range(of: mpakMarker), mpakRange.lowerBound > 0 {
            tpakEnd = mpakRange.lowerBound
        } else {
            tpakEnd = ppfData.count
        }

        // Build ASCII-lowercased copy of the TPAK prefix for fast case-insensitive byte matching
        var lowBytes = [UInt8](repeating: 0, count: tpakEnd)
        ppfData.withUnsafeBytes { raw in
            guard let src = raw.bindMemory(to: UInt8.self).baseAddress else { return }
            for i in 0..<tpakEnd {
                let b = src[i]
                lowBytes[i] = (b >= 65 && b <= 90) ? (b + 32) : b
            }
        }

        let texturesBackslash: [UInt8] = Array("textures\\".utf8)
        let texturesSlash: [UInt8] = Array("textures/".utf8)

        for base in wantedBasenames {
            let baseLow = base.lowercased()
            let exactPath = baseLow.hasPrefix("textures/")
            let path = exactPath ? baseLow : "heads/" + baseLow
            let needles = [Array(path.replacingOccurrences(of: "/", with: "\\").utf8), Array(path.utf8)]
            var decoded = false
            for needle in needles {
                var scanPos = 0
                while scanPos < tpakEnd, let hit = findBytes(needle, in: lowBytes, start: scanPos, end: tpakEnd) {
                    scanPos = hit + 1
                    let searchStart = max(0, hit - 40)
                    let s0 = exactPath ? hit : rfindBytes(texturesBackslash, in: lowBytes, start: searchStart, end: hit)
                        ?? rfindBytes(texturesSlash, in: lowBytes, start: searchStart, end: hit)
                    guard let nameStart = s0, nameStart >= 2 else { continue }

                    let slen = Int(readU16LE(ppfData, at: nameStart - 2))
                    if slen < 14 || slen > 256 || nameStart + slen + 44 > tpakEnd {
                        continue
                    }
                    if hit + needle.count != nameStart + slen - 1 || ppfData[nameStart + slen - 1] != 0 {
                        continue
                    }

                    let hdrOff = nameStart + slen
                    let fmt = readU32LE(ppfData, at: hdrOff + 4)
                    let f1  = readU32LE(ppfData, at: hdrOff + 8)
                    let w   = Int(readU32LE(ppfData, at: hdrOff + 16))
                    let h   = Int(readU32LE(ppfData, at: hdrOff + 20))
                    if f1 == 1 || w < 16 || h < 16 || w > 512 || h > 512 {
                        continue
                    }

                    let dataOff = hdrOff + 44
                    let rgba: [UInt8]?
                    if fmt == 9 || fmt == 10 || fmt == 11 {
                        let bsz = (fmt == 9) ? 8 : 16
                        let needed = max(1, (w + 3) / 4) * max(1, (h + 3) / 4) * bsz
                        if dataOff + needed > tpakEnd { continue }
                        rgba = decodeDXT(data: ppfData, offset: dataOff, width: w, height: h, fmt: fmt)
                    } else {
                        rgba = decodeRaw(data: ppfData, offset: dataOff, width: w, height: h, fmt: fmt)
                    }

                    guard var pixels = rgba else { continue }
                    var width = w
                    var height = h
                    if let crop = atlasCrops[baseLow] {
                        guard crop.x + crop.size <= w, crop.y + crop.size <= h else { continue }
                        pixels = (crop.y..<(crop.y + crop.size)).flatMap { row -> ArraySlice<UInt8> in
                            let start = (row * w + crop.x) * 4
                            return pixels[start..<(start + crop.size * 4)]
                        }
                        width = crop.size
                        height = crop.size
                    }
                    if let png = encodePNG(width: width, height: height, rgba: pixels) {
                        results[baseLow] = png
                        decoded = true
                        break
                    }
                }
                if decoded { break }
            }
        }
        return results
    }

    private static func rgb565ToRGB888(_ c: UInt16) -> (UInt8, UInt8, UInt8) {
        let r = UInt8((Int((c >> 11) & 0x1F) * 255) / 31)
        let g = UInt8((Int((c >> 5) & 0x3F) * 255) / 63)
        let b = UInt8((Int(c & 0x1F) * 255) / 31)
        return (r, g, b)
    }

    public static func decodeDXT(data: Data, offset: Int, width: Int, height: Int, fmt: UInt32) -> [UInt8]? {
        let bw = max(1, (width + 3) / 4)
        let bh = max(1, (height + 3) / 4)
        let bsz = (fmt == 9) ? 8 : 16
        if offset + bw * bh * bsz > data.count {
            return nil
        }

        var out = [UInt8](repeating: 0, count: width * height * 4)
        var pos = offset

        for by in 0..<bh {
            for bx in 0..<bw {
                var alphas = [UInt8](repeating: 255, count: 16)
                if fmt == 10 {
                    // DXT3: 64-bit explicit 4-bit alphas
                    let ab = readU64LE(data, at: pos)
                    pos += 8
                    for i in 0..<16 {
                        let a4 = UInt8((ab >> (UInt64(i) * 4)) & 0xF)
                        alphas[i] = (a4 << 4) | a4
                    }
                } else if fmt == 11 {
                    // DXT5: 2 endpoint bytes + 48-bit 3-bit indices
                    let a0 = Int(data[pos])
                    let a1 = Int(data[pos + 1])
                    var bits: UInt64 = 0
                    for k in 0..<6 {
                        bits |= UInt64(data[pos + 2 + k]) << UInt64(k * 8)
                    }
                    pos += 8
                    var lut = [UInt8](repeating: 0, count: 8)
                    lut[0] = UInt8(a0)
                    lut[1] = UInt8(a1)
                    if a0 > a1 {
                        lut[2] = UInt8((6 * a0 + 1 * a1) / 7)
                        lut[3] = UInt8((5 * a0 + 2 * a1) / 7)
                        lut[4] = UInt8((4 * a0 + 3 * a1) / 7)
                        lut[5] = UInt8((3 * a0 + 4 * a1) / 7)
                        lut[6] = UInt8((2 * a0 + 5 * a1) / 7)
                        lut[7] = UInt8((1 * a0 + 6 * a1) / 7)
                    } else {
                        lut[2] = UInt8((4 * a0 + 1 * a1) / 5)
                        lut[3] = UInt8((3 * a0 + 2 * a1) / 5)
                        lut[4] = UInt8((2 * a0 + 3 * a1) / 5)
                        lut[5] = UInt8((1 * a0 + 4 * a1) / 5)
                        lut[6] = 0
                        lut[7] = 255
                    }
                    for i in 0..<16 {
                        alphas[i] = lut[Int((bits >> UInt64(i * 3)) & 0x7)]
                    }
                }

                let c0 = readU16LE(data, at: pos)
                let c1 = readU16LE(data, at: pos + 2)
                let cidx = readU32LE(data, at: pos + 4)
                pos += 8

                let (r0, g0, b0) = rgb565ToRGB888(c0)
                let (r1, g1, b1) = rgb565ToRGB888(c1)
                let cols: [(UInt8, UInt8, UInt8, UInt8)]
                if fmt != 9 || c0 > c1 {
                    cols = [
                        (r0, g0, b0, 255),
                        (r1, g1, b1, 255),
                        (UInt8((2 * Int(r0) + Int(r1)) / 3), UInt8((2 * Int(g0) + Int(g1)) / 3), UInt8((2 * Int(b0) + Int(b1)) / 3), 255),
                        (UInt8((Int(r0) + 2 * Int(r1)) / 3), UInt8((Int(g0) + 2 * Int(g1)) / 3), UInt8((Int(b0) + 2 * Int(b1)) / 3), 255),
                    ]
                } else {
                    cols = [
                        (r0, g0, b0, 255),
                        (r1, g1, b1, 255),
                        (UInt8((Int(r0) + Int(r1)) / 2), UInt8((Int(g0) + Int(g1)) / 2), UInt8((Int(b0) + Int(b1)) / 2), 255),
                        (0, 0, 0, 0),
                    ]
                }

                for py in 0..<4 {
                    let yy = by * 4 + py
                    if yy >= height { break }
                    let rowBase = yy * width * 4
                    for px in 0..<4 {
                        let xx = bx * 4 + px
                        if xx >= width { break }
                        let i = py * 4 + px
                        let ci = Int((cidx >> UInt32(i * 2)) & 0x3)
                        let (r, g, b, ca) = cols[ci]
                        let a = (fmt == 9) ? ca : alphas[i]
                        let dst = rowBase + xx * 4
                        out[dst] = r
                        out[dst + 1] = g
                        out[dst + 2] = b
                        out[dst + 3] = a
                    }
                }
            }
        }
        return out
    }

    public static func decodeRaw(data: Data, offset: Int, width: Int, height: Int, fmt: UInt32) -> [UInt8]? {
        let n = width * height
        var out = [UInt8](repeating: 0, count: n * 4)
        switch fmt {
        case 0: // A8R8G8B8 (little-endian B, G, R, A)
            guard offset + n * 4 <= data.count else { return nil }
            for i in 0..<n {
                let s = offset + i * 4
                let d = i * 4
                out[d]     = data[s + 2]
                out[d + 1] = data[s + 1]
                out[d + 2] = data[s]
                out[d + 3] = data[s + 3]
            }
            return out
        case 1: // R8G8B8 (B, G, R)
            guard offset + n * 3 <= data.count else { return nil }
            for i in 0..<n {
                let s = offset + i * 3
                let d = i * 4
                out[d]     = data[s + 2]
                out[d + 1] = data[s + 1]
                out[d + 2] = data[s]
                out[d + 3] = 255
            }
            return out
        case 2, 3, 4:
            guard offset + n * 2 <= data.count else { return nil }
            for i in 0..<n {
                let px = readU16LE(data, at: offset + i * 2)
                let d = i * 4
                if fmt == 2 {
                    let (r, g, b) = rgb565ToRGB888(px)
                    out[d] = r; out[d + 1] = g; out[d + 2] = b; out[d + 3] = 255
                } else if fmt == 3 {
                    out[d]     = UInt8((Int((px >> 10) & 0x1F) * 255) / 31)
                    out[d + 1] = UInt8((Int((px >> 5) & 0x1F) * 255) / 31)
                    out[d + 2] = UInt8((Int(px & 0x1F) * 255) / 31)
                    out[d + 3] = (px & 0x8000) != 0 ? 255 : 0
                } else {
                    out[d]     = UInt8(Int((px >> 8) & 0xF) * 17)
                    out[d + 1] = UInt8(Int((px >> 4) & 0xF) * 17)
                    out[d + 2] = UInt8(Int(px & 0xF) * 17)
                    out[d + 3] = UInt8(Int((px >> 12) & 0xF) * 17)
                }
            }
            return out
        default:
            return nil
        }
    }

    public static func encodePNG(width: Int, height: Int, rgba: [UInt8]) -> Data? {
        guard width > 0, height > 0, rgba.count >= width * height * 4 else { return nil }
        let colorSpace = CGColorSpaceCreateDeviceRGB()
        let bitmapInfo = CGBitmapInfo(rawValue: CGImageAlphaInfo.last.rawValue)
        let data = Data(rgba)
        guard let provider = CGDataProvider(data: data as CFData),
              let cgImage = CGImage(
                width: width,
                height: height,
                bitsPerComponent: 8,
                bitsPerPixel: 32,
                bytesPerRow: width * 4,
                space: colorSpace,
                bitmapInfo: bitmapInfo,
                provider: provider,
                decode: nil,
                shouldInterpolate: false,
                intent: .defaultIntent
              ) else {
            return nil
        }
        let mutable = NSMutableData()
        guard let dest = CGImageDestinationCreateWithData(
            mutable as CFMutableData,
            UTType.png.identifier as CFString,
            1,
            nil
        ) else {
            return nil
        }
        CGImageDestinationAddImage(dest, cgImage, nil)
        guard CGImageDestinationFinalize(dest) else { return nil }
        return mutable as Data
    }

    // MARK: - Little-Endian & Byte Search Helpers

    private static func readU16LE(_ data: Data, at offset: Int) -> UInt16 {
        UInt16(data[offset]) | (UInt16(data[offset + 1]) << 8)
    }

    private static func readU32LE(_ data: Data, at offset: Int) -> UInt32 {
        UInt32(data[offset])
            | (UInt32(data[offset + 1]) << 8)
            | (UInt32(data[offset + 2]) << 16)
            | (UInt32(data[offset + 3]) << 24)
    }

    private static func readU64LE(_ data: Data, at offset: Int) -> UInt64 {
        var val: UInt64 = 0
        for i in 0..<8 {
            val |= UInt64(data[offset + i]) << UInt64(i * 8)
        }
        return val
    }

    private static func findBytes(_ needle: [UInt8], in haystack: [UInt8], start: Int, end: Int) -> Int? {
        let nLen = needle.count
        guard nLen > 0, end - start >= nLen else { return nil }
        let first = needle[0]
        let limit = end - nLen
        var i = start
        while i <= limit {
            if haystack[i] == first {
                var matched = true
                for j in 1..<nLen {
                    if haystack[i + j] != needle[j] {
                        matched = false
                        break
                    }
                }
                if matched { return i }
            }
            i += 1
        }
        return nil
    }

    private static func rfindBytes(_ needle: [UInt8], in haystack: [UInt8], start: Int, end: Int) -> Int? {
        let nLen = needle.count
        guard nLen > 0, end - start >= nLen else { return nil }
        let first = needle[0]
        var i = end - nLen
        while i >= start {
            if haystack[i] == first {
                var matched = true
                for j in 1..<nLen {
                    if haystack[i + j] != needle[j] {
                        matched = false
                        break
                    }
                }
                if matched { return i }
            }
            if i == start { break }
            i -= 1
        }
        return nil
    }
}
