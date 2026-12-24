using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;

namespace BrainTumblerMultiplayer
{
    public static class MiniJson
    {
        public static object Parse(string text)
        {
            int i = 0;
            object v = Value(text, ref i);
            Skip(text, ref i);
            if (i != text.Length)
                throw Error(text, i, "unexpected text after the value");
            return v;
        }

        static FormatException Error(string s, int i, string what)
        {
            int line = 1;
            for (int k = 0; k < i && k < s.Length; k++)
                if (s[k] == '\n') line++;
            return new FormatException("JSON line " + line + ": " + what);
        }

        static void Skip(string s, ref int i)
        {
            while (i < s.Length && char.IsWhiteSpace(s[i])) i++;
        }

        const int MaxDepth = 64;

        static object Value(string s, ref int i, int depth = 0)
        {
            if (depth > MaxDepth) throw Error(s, i, "nested too deeply");
            Skip(s, ref i);
            if (i >= s.Length) throw Error(s, i, "value expected");
            char c = s[i];
            if (c == '{') return Obj(s, ref i, depth);
            if (c == '[') return Arr(s, ref i, depth);
            if (c == '"') return Str(s, ref i);
            if (Word(s, ref i, "true")) return true;
            if (Word(s, ref i, "false")) return false;
            if (Word(s, ref i, "null")) return null;
            int start = i;
            while (i < s.Length && "+-0123456789.eE".IndexOf(s[i]) >= 0) i++;
            double d;
            if (i == start || !double.TryParse(s.Substring(start, i - start), NumberStyles.Float, CultureInfo.InvariantCulture, out d))
                throw Error(s, start, "value expected");
            return d;
        }

        static bool Word(string s, ref int i, string w)
        {
            if (string.CompareOrdinal(s, i, w, 0, w.Length) != 0) return false;
            i += w.Length;
            return true;
        }

        static Dictionary<string, object> Obj(string s, ref int i, int depth)
        {
            var d = new Dictionary<string, object>(StringComparer.Ordinal);
            i++;
            Skip(s, ref i);
            if (i < s.Length && s[i] == '}') { i++; return d; }
            while (true)
            {
                Skip(s, ref i);
                if (i >= s.Length || s[i] != '"') throw Error(s, i, "name expected");
                string k = Str(s, ref i);
                Skip(s, ref i);
                if (i >= s.Length || s[i] != ':') throw Error(s, i, "':' expected");
                i++;
                d[k] = Value(s, ref i, depth + 1);
                Skip(s, ref i);
                if (i < s.Length && s[i] == ',') { i++; continue; }
                if (i < s.Length && s[i] == '}') { i++; return d; }
                throw Error(s, i, "',' or '}' expected");
            }
        }

        static List<object> Arr(string s, ref int i, int depth)
        {
            var a = new List<object>();
            i++;
            Skip(s, ref i);
            if (i < s.Length && s[i] == ']') { i++; return a; }
            while (true)
            {
                a.Add(Value(s, ref i, depth + 1));
                Skip(s, ref i);
                if (i < s.Length && s[i] == ',') { i++; continue; }
                if (i < s.Length && s[i] == ']') { i++; return a; }
                throw Error(s, i, "',' or ']' expected");
            }
        }

        static string Str(string s, ref int i)
        {
            var b = new StringBuilder();
            i++;
            while (i < s.Length)
            {
                char c = s[i++];
                if (c == '"') return b.ToString();
                if (c != '\\') { b.Append(c); continue; }
                if (i >= s.Length) break;
                char e = s[i++];
                switch (e)
                {
                    case 'n': b.Append('\n'); break;
                    case 'r': b.Append('\r'); break;
                    case 't': b.Append('\t'); break;
                    case 'b': b.Append('\b'); break;
                    case 'f': b.Append('\f'); break;
                    case 'u':
                        if (i + 4 > s.Length) throw Error(s, i, "bad \\u escape");
                        b.Append((char)int.Parse(s.Substring(i, 4), NumberStyles.HexNumber, CultureInfo.InvariantCulture));
                        i += 4;
                        break;
                    default: b.Append(e); break;
                }
            }
            throw Error(s, i, "unterminated string");
        }

        public static string Write(object value)
        {
            var b = new StringBuilder();
            Write(b, value, 0);
            b.Append('\n');
            return b.ToString();
        }

        static void Write(StringBuilder b, object v, int indent)
        {
            string pad = new string(' ', indent + 2), end = new string(' ', indent);
            var dict = v as IDictionary<string, object>;
            var strDict = v as IDictionary<string, string>;
            var list = v as IList<object>;
            if (v == null) b.Append("null");
            else if (v is bool) b.Append((bool)v ? "true" : "false");
            else if (v is string) Quote(b, (string)v);
            else if (v is double || v is int || v is long || v is float)
                b.Append(Convert.ToDouble(v, CultureInfo.InvariantCulture).ToString("R", CultureInfo.InvariantCulture));
            else if (dict != null)
            {
                if (dict.Count == 0) { b.Append("{}"); return; }
                b.Append("{\n");
                int n = 0;
                foreach (var kv in dict)
                {
                    b.Append(pad);
                    Quote(b, kv.Key);
                    b.Append(": ");
                    Write(b, kv.Value, indent + 2);
                    b.Append(++n < dict.Count ? ",\n" : "\n");
                }
                b.Append(end).Append('}');
            }
            else if (strDict != null)
            {
                if (strDict.Count == 0) { b.Append("{}"); return; }
                b.Append("{\n");
                int n = 0;
                foreach (var kv in strDict)
                {
                    b.Append(pad);
                    Quote(b, kv.Key);
                    b.Append(": ");
                    Quote(b, kv.Value ?? "");
                    b.Append(++n < strDict.Count ? ",\n" : "\n");
                }
                b.Append(end).Append('}');
            }
            else if (list != null)
            {
                if (list.Count == 0) { b.Append("[]"); return; }
                b.Append("[\n");
                for (int k = 0; k < list.Count; k++)
                {
                    b.Append(pad);
                    Write(b, list[k], indent + 2);
                    b.Append(k + 1 < list.Count ? ",\n" : "\n");
                }
                b.Append(end).Append(']');
            }
            else Quote(b, v.ToString());
        }

        static void Quote(StringBuilder b, string s)
        {
            b.Append('"');
            foreach (char c in s)
            {
                switch (c)
                {
                    case '"': b.Append("\\\""); break;
                    case '\\': b.Append("\\\\"); break;
                    case '\n': b.Append("\\n"); break;
                    case '\r': b.Append("\\r"); break;
                    case '\t': b.Append("\\t"); break;
                    default:
                        if (c < 0x20) b.Append("\\u").Append(((int)c).ToString("x4"));
                        else b.Append(c);
                        break;
                }
            }
            b.Append('"');
        }

        public static string Str(IDictionary<string, object> o, string key, string fallback = null)
        {
            object v;
            if (o == null || !o.TryGetValue(key, out v) || v == null) return fallback;
            return v is double ? ((double)v).ToString(CultureInfo.InvariantCulture) : v.ToString();
        }

        public static bool Bool(IDictionary<string, object> o, string key, bool fallback = false)
        {
            object v;
            if (o == null || !o.TryGetValue(key, out v) || v == null) return fallback;
            if (v is bool) return (bool)v;
            if (v is double) return (double)v != 0;
            return string.Equals(v.ToString(), "true", StringComparison.OrdinalIgnoreCase) || v.ToString() == "1";
        }

        public static int Int(IDictionary<string, object> o, string key, int fallback = 0)
        {
            object v;
            if (o == null || !o.TryGetValue(key, out v) || v == null) return fallback;
            if (v is double) return (int)(double)v;
            int r;
            return int.TryParse(v.ToString(), NumberStyles.Integer, CultureInfo.InvariantCulture, out r) ? r : fallback;
        }

        public static long Long(IDictionary<string, object> o, string key, long fallback = 0)
        {
            object v;
            if (o == null || !o.TryGetValue(key, out v) || v == null) return fallback;
            if (v is double) return (long)(double)v;
            long r;
            return long.TryParse(v.ToString(), NumberStyles.Integer, CultureInfo.InvariantCulture, out r) ? r : fallback;
        }

        public static double Double(IDictionary<string, object> o, string key, double fallback = 0.0)
        {
            object v;
            if (o == null || !o.TryGetValue(key, out v) || v == null) return fallback;
            if (v is double) return (double)v;
            double r;
            return double.TryParse(v.ToString(), NumberStyles.Float, CultureInfo.InvariantCulture, out r) ? r : fallback;
        }

        public static IDictionary<string, object> Dict(IDictionary<string, object> o, string key)
        {
            object v;
            if (o == null || !o.TryGetValue(key, out v)) return null;
            return v as IDictionary<string, object>;
        }

        public static List<object> List(IDictionary<string, object> o, string key)
        {
            object v;
            if (o == null || !o.TryGetValue(key, out v)) return new List<object>();
            return v as List<object> ?? new List<object>();
        }
    }
}
