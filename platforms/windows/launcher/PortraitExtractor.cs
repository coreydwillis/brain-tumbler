using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace PsyCoopDX
{
    /// <summary>
    /// Clean-room runtime character portrait extractor for psycoopdx on Windows.
    /// Reads official in-game character sayline head textures from the user's own
    /// locally installed Psychonauts WorkResource/PCLevelPackFiles/*.ppf archives
    /// and caches decoded PNGs into %LOCALAPPDATA%\PsyCoopDX\portraits\.
    /// </summary>
    static class PortraitExtractor
    {
        sealed class PortraitSource
        {
            public readonly string[] PreferredPpfs;
            public readonly string DdsPath;
            public PortraitSource(string ddsPath, params string[] preferredPpfs)
            {
                DdsPath = ddsPath;
                PreferredPpfs = preferredPpfs;
            }
        }

        static readonly Dictionary<string, PortraitSource> Sources = new Dictionary<string, PortraitSource>(StringComparer.OrdinalIgnoreCase)
        {
            { "raz",          new PortraitSource("raz.dds", "ASCO.ppf", "CAMA.ppf") },
            { "lili",         new PortraitSource("lili.dds", "ASLB.ppf", "CAMA.ppf") },
            { "dogen",        new PortraitSource("dogen.dds", "common.ppf") },
            { "sasha",        new PortraitSource("sasha_sayline.dds", "ASLB.ppf", "CASA.ppf") },
            { "milla",        new PortraitSource("milla.dds", "ASLB.ppf", "MIFL.ppf") },
            { "ford",         new PortraitSource("fordjanitor_sayline.dds", "CABH.ppf", "CAJA.ppf") },
            { "oleander",     new PortraitSource("coach.dds", "ASCO.ppf", "BBA1.ppf") },
            { "boyd",         new PortraitSource("boyd.dds", "ASGR.ppf", "MMI1.ppf") },
            { "straitjacket", new PortraitSource("raz.dds", "ASCO.ppf", "CAMA.ppf") },
            { "bobby",        new PortraitSource("bobby.dds", "common.ppf") },
            { "censor",       new PortraitSource("censoricon.dds", "BVRB.ppf", "SACU.ppf") },
            { "sheegor",      new PortraitSource("sheegor_sayline.dds", "ASLB.ppf", "ASUP.ppf") },
            { "loboto",       new PortraitSource("lobato_sayline.dds", "common.ppf", "ASLB.ppf") },
            { "gman",         new PortraitSource("gman.dds", "MMI1.ppf", "MMI2.ppf") },
            { "gloria",       new PortraitSource("gloria.dds", "ASGR.ppf", "THMS.ppf") },
            { "fred",         new PortraitSource("fred.dds", "ASCO.ppf", "WWMA.ppf") },
            { "chloe",        new PortraitSource("chloe.dds", "common.ppf") },
            { "benny",        new PortraitSource("benny.dds", "common.ppf") },
            { "maloof",       new PortraitSource("maloof.dds", "common.ppf") },
            { "mikhail",      new PortraitSource("mikhail.dds", "common.ppf") },
            { "phoebe",       new PortraitSource("phoebe.dds", "common.ppf") },
            { "quentin",      new PortraitSource("quentin.dds", "common.ppf") },
            { "vernon",       new PortraitSource("vernon.dds", "common.ppf") },
            { "edgar",        new PortraitSource("edgar.dds", "ASCO.ppf", "BVES.ppf") },
            { "matador",      new PortraitSource("matador.dds", "BVMA.ppf", "BVRB.ppf") },
            { "cobra",        new PortraitSource("cobra_sayline.dds", "BVWC.ppf", "BVRB.ppf") },
            { "napoleon",     new PortraitSource("napoleon_sayline.dds", "WWMA.ppf") },
            { "bvraz",        new PortraitSource("bvraz.dds", "BVES.ppf", "BVRB.ppf") },
            { "ninjaford",    new PortraitSource("fordninja_sayline.dds", "ASCO.ppf", "CAJA.ppf") },
            { "chefford",     new PortraitSource("fordcook_sayline.dds", "CALI.ppf", "CAMA.ppf") },
            { "kidcoach",     new PortraitSource("kidcoach.dds", "MCBB.ppf", "MCTC.ppf") },
            { "butcher",      new PortraitSource("butcher.dds", "MCBB.ppf", "MCTC.ppf") },
            { "fredtshirt",   new PortraitSource("fred_ww.dds", "WWMA.ppf", "ASCO.ppf") },
            { "crystal",      new PortraitSource("crystal.dds", "common.ppf") },
            { "elton",        new PortraitSource("elton.dds", "common.ppf") },
            { "nils",         new PortraitSource("nils.dds", "common.ppf") },
            { "jt",           new PortraitSource("jt.dds", "common.ppf") },
            { "kitty",        new PortraitSource("kitty.dds", "common.ppf") },
            { "franke",       new PortraitSource("franke.dds", "common.ppf") },
            { "clem",         new PortraitSource("clem.dds", "common.ppf") },
            { "scoutford",    new PortraitSource("fordscout_sayline.dds", "ASGR.ppf", "CABH.ppf") },
            { "skipperford",  new PortraitSource("fordskipper_sayline.dds", "CABH.ppf") },
            { "tiger",        new PortraitSource("tiger_sayline.dds", "BVWT.ppf", "BVRB.ppf") },
            { "dragon",       new PortraitSource("dragon_sayline.dds", "BVWD.ppf", "BVRB.ppf") },
            { "eagle",        new PortraitSource("eagle_sayline.dds", "BVWE.ppf", "BVRB.ppf") },
            { "crispin",      new PortraitSource("cryspen.dds", "ASCO.ppf", "ASUP.ppf") },
            { "becky",        new PortraitSource("becky_sayline.dds", "THMS.ppf") },
            { "jasper",       new PortraitSource("jasper_sayline.dds", "THFB.ppf", "THMS.ppf") },
            { "phantom",      new PortraitSource("phantom_sayline.dds", "THCW.ppf", "THMS.ppf") },
            { "denmother",    new PortraitSource("denmother.dds", "MMDM.ppf", "MMI2.ppf") },
            { "squirt",       new PortraitSource("rainbowsquirt_sayline.dds", "MMI1.ppf", "MMI2.ppf") },
            { "kochamara",    new PortraitSource("ultracoach.dds", "LOCB.ppf", "LOMA.ppf") },
            { "knifethrower", new PortraitSource("butchersilhouette.dds", "MCTC.ppf", "MCBB.ppf") },
            { "augustus",     new PortraitSource("evilrazdad.dds", "MCBB.ppf", "MCTC.ppf") },
            { "demonbunny",   new PortraitSource("demonchildren.dds", "MIFL.ppf", "THFB.ppf") },
            { "burlycensor",  new PortraitSource("suicidecensoricon.dds", "BVRB.ppf", "SACU.ppf") },
            { "bulldog",      new PortraitSource("streetpainter_bulldog.dds", "BVES.ppf", "BVRB.ppf") },
            { "knight",       new PortraitSource("knight_sayline.dds", "WWMA.ppf") },
            { "milka",        new PortraitSource("milka.dds", "common.ppf") },
            { "chops",        new PortraitSource("chops.dds", "common.ppf") },
            { "elka", new PortraitSource("textures/icons/inventoryitems/co_brainpolaroidelka.dds", "common.ppf") },
            { "bear", new PortraitSource("textures/characters/bear/bear.dds", "CAGP.ppf") },
            { "cougar", new PortraitSource("textures/characters/cougar/cougar.dds", "CAGP.ppf") },
            { "elodio", new PortraitSource("textures/leveltextures/bv_blackvelvetopia/bv_healthbar_bull.dds", "BVMA.ppf") },
            { "linda", new PortraitSource("textures/leveltextures/ll_lungfishlair/ll_healthbar_lungfish.dds", "LLLL.ppf") },
            { "megacensor", new PortraitSource("textures/leveltextures/sa_sashabrain/sa_healthbar_megacensor.dds", "SACU.ppf") },
            { "squirrel", new PortraitSource("textures/characters/squirrel/squirrel.dds", "CAGP.ppf") },
            { "salamander", new PortraitSource("textures/characters/salamander/salamander.dds", "CAGP.ppf") },
        };

        static readonly Dictionary<string, Rectangle> AtlasCrops = new Dictionary<string, Rectangle>(StringComparer.OrdinalIgnoreCase)
        {
            { "textures/icons/inventoryitems/co_brainpolaroidelka.dds", new Rectangle(19, 6, 100, 100) },
            { "textures/characters/bear/bear.dds", new Rectangle(0, 181, 75, 75) },
            { "textures/characters/cougar/cougar.dds", new Rectangle(88, 196, 60, 60) },
            { "textures/leveltextures/bv_blackvelvetopia/bv_healthbar_bull.dds", new Rectangle(61, 6, 114, 114) },
            { "textures/leveltextures/ll_lungfishlair/ll_healthbar_lungfish.dds", new Rectangle(61, 6, 114, 114) },
            { "textures/leveltextures/sa_sashabrain/sa_healthbar_megacensor.dds", new Rectangle(61, 6, 114, 114) },
            { "textures/characters/squirrel/squirrel.dds", new Rectangle(67, 174, 78, 78) },
            { "textures/characters/salamander/salamander.dds", new Rectangle(74, 80, 48, 48) },
        };

        static bool HasAtlasPortraits(Dictionary<string, string> portraits)
        {
            foreach (var source in Sources)
                if (AtlasCrops.ContainsKey(source.Value.DdsPath) && !portraits.ContainsKey(source.Key)) return false;
            return true;
        }

        public static string CacheDir
        {
            get
            {
                return Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                    "PsyCoopDX", "portraits");
            }
        }

        public static string GetCachedPortraitPath(string charId)
        {
            if (string.IsNullOrEmpty(charId)) return null;
            var p = Path.Combine(CacheDir, charId + ".png");
            return File.Exists(p) ? p : null;
        }

        public static Dictionary<string, string> ExtractAll(string gameDir, string cacheDirectory = null)
        {
            var result = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            var cacheDir = cacheDirectory ?? CacheDir;
            var marker = Path.Combine(cacheDir, ".portraits_v2");

            foreach (var cid in Sources.Keys)
            {
                var cached = Path.Combine(cacheDir, cid + ".png");
                if (File.Exists(cached)) result[cid] = cached;
            }
            if (File.Exists(marker) && HasAtlasPortraits(result)) return result;

            var packDir = FindPackfilesDir(gameDir);
            if (string.IsNullOrEmpty(packDir)) return result;

            try { Directory.CreateDirectory(cacheDir); }
            catch (Exception) { return result; }

            var ppfMap = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                foreach (var file in Directory.GetFiles(packDir, "*.ppf"))
                    ppfMap[Path.GetFileName(file)] = file;
            }
            catch (Exception) { return result; }

            var ppfToBases = new Dictionary<string, HashSet<string>>(StringComparer.OrdinalIgnoreCase);
            var baseToCids = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
            foreach (var kv in Sources)
            {
                var cid = kv.Key;
                var target = Path.Combine(cacheDir, cid + ".png");
                if (File.Exists(target))
                {
                    result[cid] = target;
                    continue;
                }
                var baseLow = kv.Value.DdsPath.ToLowerInvariant();
                List<string> cidList;
                if (!baseToCids.TryGetValue(baseLow, out cidList))
                {
                    cidList = new List<string>();
                    baseToCids[baseLow] = cidList;
                }
                cidList.Add(cid);

                string chosen = null;
                foreach (var pref in kv.Value.PreferredPpfs)
                {
                    if (ppfMap.ContainsKey(pref))
                    {
                        chosen = pref;
                        break;
                    }
                }
                if (chosen != null)
                {
                    HashSet<string> set;
                    if (!ppfToBases.TryGetValue(chosen, out set))
                    {
                        set = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                        ppfToBases[chosen] = set;
                    }
                    set.Add(baseLow);
                }
            }

            var extracted = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            foreach (var kv in ppfToBases)
            {
                var pending = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (var b in kv.Value)
                    if (!extracted.ContainsKey(b)) pending.Add(b);
                if (pending.Count == 0) continue;

                byte[] raw;
                try { raw = File.ReadAllBytes(ppfMap[kv.Key]); }
                catch (Exception) { continue; }

                foreach (var item in ExtractFromPpf(raw, pending))
                    extracted[item.Key] = item.Value;
            }

            foreach (var kv in extracted)
            {
                List<string> cids;
                if (!baseToCids.TryGetValue(kv.Key, out cids)) continue;
                foreach (var cid in cids)
                {
                    var dst = Path.Combine(cacheDir, cid + ".png");
                    var tmp = Path.Combine(cacheDir, "." + cid + ".png.tmp");
                    try
                    {
                        File.WriteAllBytes(tmp, kv.Value);
                        if (File.Exists(dst)) File.Delete(dst);
                        File.Move(tmp, dst);
                        result[cid] = dst;
                    }
                    catch (Exception)
                    {
                        try { if (File.Exists(tmp)) File.Delete(tmp); } catch (Exception) { }
                    }
                }
            }

            if (HasAtlasPortraits(result))
            {
                try { File.WriteAllText(marker, "extracted=" + result.Count + "\n", Encoding.UTF8); }
                catch (Exception) { }
            }
            return result;
        }

        static string FindPackfilesDir(string gameDir)
        {
            if (string.IsNullOrWhiteSpace(gameDir)) return null;
            string[] cands =
            {
                Path.Combine(gameDir, "WorkResource", "PCLevelPackFiles"),
                Path.Combine(gameDir, "game", "WorkResource", "PCLevelPackFiles"),
                Path.Combine(Path.GetDirectoryName(gameDir) ?? gameDir, "WorkResource", "PCLevelPackFiles"),
            };
            foreach (var c in cands)
                if (Directory.Exists(c)) return c;
            return null;
        }

        static int FindAscii(byte[] haystack, int start, int end, byte[] needle)
        {
            int limit = end - needle.Length;
            for (int i = start; i <= limit; i++)
            {
                int j = 0;
                for (; j < needle.Length; j++)
                    if (haystack[i + j] != needle[j]) break;
                if (j == needle.Length) return i;
            }
            return -1;
        }

        static int RFindAscii(byte[] haystack, int start, int end, byte[] needle)
        {
            int limit = end - needle.Length;
            for (int i = limit; i >= start; i--)
            {
                int j = 0;
                for (; j < needle.Length; j++)
                    if (haystack[i + j] != needle[j]) break;
                if (j == needle.Length) return i;
            }
            return -1;
        }

        static Dictionary<string, byte[]> ExtractFromPpf(byte[] ppf, HashSet<string> wanted)
        {
            var results = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            if (wanted.Count == 0 || ppf.Length < 64) return results;

            var mpakSig = Encoding.ASCII.GetBytes("MPAK");
            int mpakIdx = FindAscii(ppf, 0, ppf.Length, mpakSig);
            int tpakEnd = mpakIdx > 0 ? mpakIdx : ppf.Length;

            var low = new byte[tpakEnd];
            for (int i = 0; i < tpakEnd; i++)
            {
                byte b = ppf[i];
                low[i] = (b >= (byte)'A' && b <= (byte)'Z') ? (byte)(b + 32) : b;
            }

            var texBs = Encoding.ASCII.GetBytes("textures\\");
            var texFs = Encoding.ASCII.GetBytes("textures/");

            foreach (var baseName in wanted)
            {
                bool found = false;
                bool exactPath = baseName.StartsWith("textures/", StringComparison.Ordinal);
                string path = exactPath ? baseName : "heads/" + baseName;
                byte[][] seps = { Encoding.ASCII.GetBytes(path.Replace('/', '\\')), Encoding.ASCII.GetBytes(path) };
                foreach (var sep in seps)
                {
                    int scanPos = 0;
                    while (scanPos < tpakEnd)
                    {
                        int hit = FindAscii(low, scanPos, tpakEnd, sep);
                        if (hit < 0) break;
                        scanPos = hit + 1;

                        int minS = Math.Max(0, hit - 40);
                        int s0 = exactPath ? hit : Math.Max(RFindAscii(low, minS, hit, texBs),
                            RFindAscii(low, minS, hit, texFs));
                        if (s0 < 2) continue;

                        int slen = BitConverter.ToUInt16(ppf, s0 - 2);
                        if (slen < 14 || slen > 256 || s0 + slen + 44 > tpakEnd) continue;
                        if (hit + sep.Length != s0 + slen - 1 || ppf[s0 + slen - 1] != 0) continue;

                        int hdrOff = s0 + slen;
                        uint fmt = BitConverter.ToUInt32(ppf, hdrOff + 4);
                        uint f1 = BitConverter.ToUInt32(ppf, hdrOff + 8);
                        uint w = BitConverter.ToUInt32(ppf, hdrOff + 16);
                        uint h = BitConverter.ToUInt32(ppf, hdrOff + 20);
                        if (f1 == 1 || w < 16 || h < 16 || w > 512 || h > 512) continue;

                        int dataOff = hdrOff + 44;
                        byte[] bgra;
                        if (fmt == 9 || fmt == 10 || fmt == 11)
                        {
                            int bsz = fmt == 9 ? 8 : 16;
                            int needed = Math.Max(1, ((int)w + 3) / 4) * Math.Max(1, ((int)h + 3) / 4) * bsz;
                            if (dataOff + needed > tpakEnd) continue;
                            bgra = DecodeDxtBgra(ppf, dataOff, (int)w, (int)h, (int)fmt);
                        }
                        else
                        {
                            bgra = DecodeRawBgra(ppf, dataOff, (int)w, (int)h, (int)fmt);
                            if (bgra == null) continue;
                        }

                        Rectangle crop;
                        if (AtlasCrops.TryGetValue(baseName, out crop))
                        {
                            if (crop.Right > w || crop.Bottom > h) continue;
                            var pixels = new byte[crop.Width * crop.Height * 4];
                            for (int row = 0; row < crop.Height; row++)
                                Buffer.BlockCopy(bgra, ((row + crop.Y) * (int)w + crop.X) * 4,
                                    pixels, row * crop.Width * 4, crop.Width * 4);
                            bgra = pixels;
                            w = (uint)crop.Width;
                            h = (uint)crop.Height;
                        }
                        results[baseName] = EncodePngBgra((int)w, (int)h, bgra);
                        found = true;
                        break;
                    }
                    if (found) break;
                }
            }
            return results;
        }

        static void Rgb565ToRgb888(ushort c, out byte r, out byte g, out byte b)
        {
            r = (byte)(((c >> 11) & 0x1F) * 255 / 31);
            g = (byte)(((c >> 5) & 0x3F) * 255 / 63);
            b = (byte)((c & 0x1F) * 255 / 31);
        }

        static byte[] DecodeDxtBgra(byte[] data, int offset, int w, int h, int fmt)
        {
            var output = new byte[w * h * 4];
            int bw = Math.Max(1, (w + 3) / 4);
            int bh = Math.Max(1, (h + 3) / 4);
            int pos = offset;
            var alphas = new byte[16];
            var lut = new byte[8];
            var colR = new byte[4];
            var colG = new byte[4];
            var colB = new byte[4];
            var colA = new byte[4];

            for (int by = 0; by < bh; by++)
            {
                for (int bx = 0; bx < bw; bx++)
                {
                    if (fmt == 10)
                    {
                        ulong ab = BitConverter.ToUInt64(data, pos);
                        pos += 8;
                        for (int i = 0; i < 16; i++)
                        {
                            byte a4 = (byte)((ab >> (i * 4)) & 0xF);
                            alphas[i] = (byte)((a4 << 4) | a4);
                        }
                    }
                    else if (fmt == 11)
                    {
                        byte a0 = data[pos];
                        byte a1 = data[pos + 1];
                        ulong bits = 0;
                        for (int k = 0; k < 6; k++)
                            bits |= ((ulong)data[pos + 2 + k]) << (k * 8);
                        pos += 8;
                        lut[0] = a0;
                        lut[1] = a1;
                        if (a0 > a1)
                        {
                            lut[2] = (byte)((6 * a0 + 1 * a1) / 7);
                            lut[3] = (byte)((5 * a0 + 2 * a1) / 7);
                            lut[4] = (byte)((4 * a0 + 3 * a1) / 7);
                            lut[5] = (byte)((3 * a0 + 4 * a1) / 7);
                            lut[6] = (byte)((2 * a0 + 5 * a1) / 7);
                            lut[7] = (byte)((1 * a0 + 6 * a1) / 7);
                        }
                        else
                        {
                            lut[2] = (byte)((4 * a0 + 1 * a1) / 5);
                            lut[3] = (byte)((3 * a0 + 2 * a1) / 5);
                            lut[4] = (byte)((2 * a0 + 3 * a1) / 5);
                            lut[5] = (byte)((1 * a0 + 4 * a1) / 5);
                            lut[6] = 0;
                            lut[7] = 255;
                        }
                        for (int i = 0; i < 16; i++)
                            alphas[i] = lut[(int)((bits >> (i * 3)) & 0x7)];
                    }
                    else
                    {
                        for (int i = 0; i < 16; i++) alphas[i] = 255;
                    }

                    ushort c0 = BitConverter.ToUInt16(data, pos);
                    ushort c1 = BitConverter.ToUInt16(data, pos + 2);
                    uint cidx = BitConverter.ToUInt32(data, pos + 4);
                    pos += 8;

                    byte r0, g0, b0, r1, g1, b1;
                    Rgb565ToRgb888(c0, out r0, out g0, out b0);
                    Rgb565ToRgb888(c1, out r1, out g1, out b1);

                    colR[0] = r0; colG[0] = g0; colB[0] = b0; colA[0] = 255;
                    colR[1] = r1; colG[1] = g1; colB[1] = b1; colA[1] = 255;
                    if (fmt != 9 || c0 > c1)
                    {
                        colR[2] = (byte)((2 * r0 + r1) / 3);
                        colG[2] = (byte)((2 * g0 + g1) / 3);
                        colB[2] = (byte)((2 * b0 + b1) / 3);
                        colA[2] = 255;
                        colR[3] = (byte)((r0 + 2 * r1) / 3);
                        colG[3] = (byte)((g0 + 2 * g1) / 3);
                        colB[3] = (byte)((b0 + 2 * b1) / 3);
                        colA[3] = 255;
                    }
                    else
                    {
                        colR[2] = (byte)((r0 + r1) / 2);
                        colG[2] = (byte)((g0 + g1) / 2);
                        colB[2] = (byte)((b0 + b1) / 2);
                        colA[2] = 255;
                        colR[3] = 0; colG[3] = 0; colB[3] = 0; colA[3] = 0;
                    }

                    for (int py = 0; py < 4; py++)
                    {
                        int yy = by * 4 + py;
                        if (yy >= h) break;
                        int rowBase = yy * w * 4;
                        for (int px = 0; px < 4; px++)
                        {
                            int xx = bx * 4 + px;
                            if (xx >= w) break;
                            int i = py * 4 + px;
                            int ci = (int)((cidx >> (i * 2)) & 0x3);
                            int dst = rowBase + xx * 4;
                            output[dst] = colB[ci];
                            output[dst + 1] = colG[ci];
                            output[dst + 2] = colR[ci];
                            output[dst + 3] = fmt == 9 ? colA[ci] : alphas[i];
                        }
                    }
                }
            }
            return output;
        }

        static byte[] DecodeRawBgra(byte[] data, int offset, int w, int h, int fmt)
        {
            int n = w * h;
            var output = new byte[n * 4];
            if (fmt == 0)
            {
                if (offset + n * 4 > data.Length) return null;
                Buffer.BlockCopy(data, offset, output, 0, n * 4);
                return output;
            }
            if (fmt == 1)
            {
                if (offset + n * 3 > data.Length) return null;
                for (int i = 0; i < n; i++)
                {
                    int s = offset + i * 3;
                    int d = i * 4;
                    output[d] = data[s];
                    output[d + 1] = data[s + 1];
                    output[d + 2] = data[s + 2];
                    output[d + 3] = 255;
                }
                return output;
            }
            if (fmt == 2 || fmt == 3 || fmt == 4)
            {
                if (offset + n * 2 > data.Length) return null;
                for (int i = 0; i < n; i++)
                {
                    ushort px = BitConverter.ToUInt16(data, offset + i * 2);
                    int d = i * 4;
                    byte r, g, b, a;
                    if (fmt == 2)
                    {
                        Rgb565ToRgb888(px, out r, out g, out b);
                        a = 255;
                    }
                    else if (fmt == 3)
                    {
                        r = (byte)(((px >> 10) & 0x1F) * 255 / 31);
                        g = (byte)(((px >> 5) & 0x1F) * 255 / 31);
                        b = (byte)((px & 0x1F) * 255 / 31);
                        a = (byte)((px & 0x8000) != 0 ? 255 : 0);
                    }
                    else
                    {
                        r = (byte)(((px >> 8) & 0xF) * 17);
                        g = (byte)(((px >> 4) & 0xF) * 17);
                        b = (byte)((px & 0xF) * 17);
                        a = (byte)(((px >> 12) & 0xF) * 17);
                    }
                    output[d] = b;
                    output[d + 1] = g;
                    output[d + 2] = r;
                    output[d + 3] = a;
                }
                return output;
            }
            return null;
        }

        static byte[] EncodePngBgra(int w, int h, byte[] bgra)
        {
            using (var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb))
            {
                var rect = new Rectangle(0, 0, w, h);
                var bd = bmp.LockBits(rect, ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
                try
                {
                    if (bd.Stride == w * 4)
                    {
                        Marshal.Copy(bgra, 0, bd.Scan0, bgra.Length);
                    }
                    else
                    {
                        for (int y = 0; y < h; y++)
                            Marshal.Copy(bgra, y * w * 4, IntPtr.Add(bd.Scan0, y * bd.Stride), w * 4);
                    }
                }
                finally
                {
                    bmp.UnlockBits(bd);
                }
                using (var ms = new MemoryStream())
                {
                    bmp.Save(ms, ImageFormat.Png);
                    return ms.ToArray();
                }
            }
        }
    }
}
