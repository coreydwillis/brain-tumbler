using System;
using System.Linq;
using System.Text.RegularExpressions;

namespace BrainTumbler
{
    class SearchItem
    {
        internal readonly string Tab, Title, Keywords;
        internal SearchItem(string tab, string title, string keywords)
        {
            Tab = tab; Title = title; Keywords = keywords;
        }
    }

    static partial class SettingsSearch
    {
        static string[] Words(string text)
        {
            return Regex.Matches(text.ToLowerInvariant(), "[a-z0-9]+").Cast<Match>().Select(m => m.Value).ToArray();
        }

        internal static SearchItem[] Find(string query)
        {
            var tokens = Words(query);
            if (tokens.Length == 0) return new SearchItem[0];
            var phrase = string.Join(" ", tokens);
            // These controls are available in the native Windows launcher only.
            var windowsItems = new[] { new SearchItem("graphics", "4:3 Videos", "cutscenes opening bink pillarbox aspect black bars") };
            return Catalog.Concat(windowsItems).Select((item, index) =>
            {
                var name = string.Join(" ", Words(item.Title));
                var haystack = (name + " " + item.Tab + " " + item.Keywords).ToLowerInvariant();
                bool matches = tokens.All(haystack.Contains);
                int rank = name.StartsWith(phrase, StringComparison.Ordinal) ? 0 : name.Contains(phrase) ? 1 :
                    tokens.All(name.Contains) ? 2 : 3;
                return new { item, index, matches, rank };
            }).Where(x => x.matches).OrderBy(x => x.rank).ThenBy(x => x.index).Take(12).Select(x => x.item).ToArray();
        }
    }
}
