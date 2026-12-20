using System;
using System.Collections.Generic;
using System.Numerics;
using System.Security.Cryptography;
using System.Text;

namespace PsyCoopDX
{
    // Checks Ed25519 signatures (RFC 8032), so the launcher can trust a release's signed
    // SHA256SUMS without any extra library. It runs once per update, so speed doesn't matter.
    static class Ed25519
    {
        static readonly BigInteger P = BigInteger.Pow(2, 255) - 19;
        static readonly BigInteger L = BigInteger.Pow(2, 252) + BigInteger.Parse("27742317777372353535851937790883648493");
        static readonly BigInteger D = Mod(-121665 * Inv(121666));
        static readonly BigInteger SqrtM1 = BigInteger.ModPow(2, (P - 1) / 4, P);
        static readonly BigInteger[] G = BasePoint();

        static BigInteger Mod(BigInteger a)
        {
            var r = a % P;
            return r.Sign < 0 ? r + P : r;
        }

        static BigInteger Inv(BigInteger a)
        {
            return BigInteger.ModPow(Mod(a), P - 2, P);
        }

        static BigInteger FromLittleEndian(byte[] data, int offset, int count)
        {
            var buf = new byte[count + 1]; // the extra zero byte keeps the number positive
            Array.Copy(data, offset, buf, 0, count);
            return new BigInteger(buf);
        }

        static BigInteger[] Add(BigInteger[] a, BigInteger[] b)
        {
            var k = Mod((a[1] - a[0]) * (b[1] - b[0]));
            var l = Mod((a[1] + a[0]) * (b[1] + b[0]));
            var c = Mod(2 * a[3] * b[3] * D);
            var d = Mod(2 * a[2] * b[2]);
            BigInteger e = l - k, f = d - c, g = d + c, h = l + k;
            return new[] { Mod(e * f), Mod(g * h), Mod(f * g), Mod(e * h) };
        }

        static BigInteger[] Multiply(BigInteger s, BigInteger[] point)
        {
            var result = new[] { BigInteger.Zero, BigInteger.One, BigInteger.One, BigInteger.Zero };
            while (s.Sign > 0)
            {
                if (!s.IsEven) result = Add(result, point);
                point = Add(point, point);
                s >>= 1;
            }
            return result;
        }

        static bool RecoverX(BigInteger y, bool sign, out BigInteger x)
        {
            x = BigInteger.Zero;
            if (y >= P) return false;
            var x2 = Mod((y * y - 1) * Inv(D * y * y + 1));
            if (x2.IsZero) return !sign;
            x = BigInteger.ModPow(x2, (P + 3) / 8, P);
            if (!Mod(x * x - x2).IsZero) x = Mod(x * SqrtM1);
            if (!Mod(x * x - x2).IsZero) return false;
            if (!x.IsEven != sign) x = P - x;
            return true;
        }

        static BigInteger[] Decompress(byte[] data, int offset)
        {
            var y = FromLittleEndian(data, offset, 32);
            bool sign = (data[offset + 31] & 0x80) != 0;
            y &= (BigInteger.One << 255) - 1;
            BigInteger x;
            if (!RecoverX(y, sign, out x)) return null;
            return new[] { x, y, BigInteger.One, Mod(x * y) };
        }

        static BigInteger[] BasePoint()
        {
            var y = Mod(4 * Inv(5));
            BigInteger x;
            RecoverX(y, false, out x);
            return new[] { x, y, BigInteger.One, Mod(x * y) };
        }

        static bool SamePoint(BigInteger[] a, BigInteger[] b)
        {
            return Mod(a[0] * b[2] - b[0] * a[2]).IsZero && Mod(a[1] * b[2] - b[1] * a[2]).IsZero;
        }

        public static bool Verify(byte[] publicKey, byte[] message, byte[] signature)
        {
            if (publicKey == null || message == null || signature == null || publicKey.Length != 32 || signature.Length != 64)
                return false;
            var a = Decompress(publicKey, 0);
            var r = Decompress(signature, 0);
            if (a == null || r == null) return false;
            var s = FromLittleEndian(signature, 32, 32);
            if (s >= L) return false;
            byte[] digest;
            using (var sha = SHA512.Create())
            {
                var input = new byte[64 + message.Length];
                Array.Copy(signature, 0, input, 0, 32);
                Array.Copy(publicKey, 0, input, 32, 32);
                Array.Copy(message, 0, input, 64, message.Length);
                digest = sha.ComputeHash(input);
            }
            var h = FromLittleEndian(digest, 0, 64) % L;
            return SamePoint(Multiply(s, G), Add(r, Multiply(h, a)));
        }

        public static bool VerifyHex(string publicKeyHex, string messageHex, string signatureHex)
        {
            return Verify(FromHex(publicKeyHex), FromHex(messageHex), FromHex(signatureHex));
        }

        static byte[] FromHex(string hex)
        {
            hex = hex ?? "";
            var bytes = new byte[hex.Length / 2];
            for (int i = 0; i < bytes.Length; i++)
                bytes[i] = Convert.ToByte(hex.Substring(i * 2, 2), 16);
            return bytes;
        }

        // Reads SHA256SUMS ("<hex>  <file name>" lines) into a name -> hash map.
        public static Dictionary<string, string> ParseSums(string text)
        {
            var sums = new Dictionary<string, string>(StringComparer.Ordinal);
            foreach (var raw in (text ?? "").Split('\n'))
            {
                var line = raw.Trim();
                if (line.Length < 67) continue;
                var hex = line.Substring(0, 64);
                bool isHex = true;
                foreach (var ch in hex)
                    if (!Uri.IsHexDigit(ch)) { isHex = false; break; }
                if (!isHex || (line[64] != ' ' && line[64] != '\t')) continue;
                var name = line.Substring(65).TrimStart(' ', '\t');
                if (name.StartsWith("*", StringComparison.Ordinal)) name = name.Substring(1);
                name = name.Trim();
                if (name.Length > 0) sums[name] = hex.ToLowerInvariant();
            }
            return sums;
        }

        // What the release workflow signs: the tag on one line, then SHA256SUMS. Signing the tag
        // ties the list to its release, so an older release can't be passed off as a newer one.
        public static byte[] ReleaseMessage(string tag, byte[] sums)
        {
            var head = Encoding.UTF8.GetBytes("PsyCoopDX release " + (tag ?? "") + "\n");
            var message = new byte[head.Length + sums.Length];
            Array.Copy(head, message, head.Length);
            Array.Copy(sums, 0, message, head.Length, sums.Length);
            return message;
        }

        // Returns the asset's hash from a SHA256SUMS that the given key signed for this tag, or throws.
        public static string SignedSha256(byte[] sums, string signatureBase64, string assetName, string tag, string publicKeyBase64)
        {
            byte[] key, sig;
            try
            {
                key = Convert.FromBase64String((publicKeyBase64 ?? "").Trim());
                sig = Convert.FromBase64String((signatureBase64 ?? "").Trim());
            }
            catch (FormatException)
            {
                throw new InvalidOperationException("The release signature isn't readable.");
            }
            if (!Verify(key, ReleaseMessage(tag, sums), sig))
                throw new InvalidOperationException("The file list isn't signed by PsyCoopDX for " + tag + ".");
            string hex;
            if (!ParseSums(Encoding.UTF8.GetString(sums)).TryGetValue(assetName ?? "", out hex))
                throw new InvalidOperationException(assetName + " isn't in the release's signed file list.");
            return hex;
        }
    }
}
