// A port said: each file's changes as a diff, what was done and why, what changes who runs code, what is left and
// what is offered and not applied; as text for `purr port` and as JSON for Unity's window. Paths are said as `name`
// gives them.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;

namespace PurrNet.Cheetah.CSharp.Porting
{
    public static partial class Porter
    {
        // The words of a step, as a line of what was done starts
        static string StepWord(string step) => step switch
        {
            "simulated" => "simulated",
            "under" => "simulated",
            "using" => "using",
            "names" => "names",
            "mark" => "marked",
            "partial" => "partial",
            "view" => "wrapped",
            "command" => "command",
            _ => "fixed",
        };

        // The text `purr port` prints. With `diff`, each changed file's diff first
        public static string Say(PortResult result, Func<string, string> name, bool diff = true)
        {
            var text = new StringBuilder();
            foreach (var file in result.Files)
            {
                string path = name(file.Path);
                if (file.LeftAlone != null)
                {
                    // ...but for a call made a command's, which its diff shows
                    text.Append(path).Append(": left alone: ").Append(file.LeftAlone).Append('\n');
                    if (diff && file.Changed)
                        text.Append(Diff(Decode(file.Before), Decode(file.After), path));
                    continue;
                }
                if (!file.Changed)
                {
                    text.Append(path).Append(": nothing to change\n");
                    continue;
                }
                text.Append(path).Append(": ported").Append(file.BroughtIn != null ? " (not chosen: " + file.BroughtIn + ")" : "").Append('\n');
                if (diff)
                    text.Append(Diff(Decode(file.Before), Decode(file.After), path));
            }
            var done = result.Files.SelectMany(f => f.Changes.Where(c => !c.ChangesWhoRuns).Select(c => (f, c))).ToList();
            if (done.Count > 0)
            {
                text.Append("\nDone:\n");
                foreach (var (f, c) in done)
                    text.Append("  ").Append(name(f.Path)).Append(':').Append(c.Line).Append(": ").Append(StepWord(c.Step)).Append(": ").Append(c.What)
                        .Append(c.Why.Length > 0 ? ": " + c.Why : "").Append('\n');
            }
            var runs = result.Files.SelectMany(f => f.Changes.Where(c => c.ChangesWhoRuns).Select(c => (f, c))).ToList();
            if (runs.Count > 0)
            {
                text.Append("\nCheck who runs these now:\n");
                foreach (var (f, c) in runs)
                    text.Append("  ").Append(name(f.Path)).Append(':').Append(c.Line).Append(": ").Append(c.What).Append(": ").Append(c.Why).Append('\n');
            }
            if (result.CSharpErrors.Count > 0)
            {
                text.Append("\nLeft for you: these scripts don't compile. Fix these C# errors, then port again:\n");
                foreach (var error in result.CSharpErrors.Take(20))
                    text.Append("  ").Append(name(error.Path)).Append(':').Append(error.Lines[0]).Append(": ").Append(error.Id).Append(": ").Append(error.Message).Append('\n');
                if (result.CSharpErrors.Count > 20)
                    text.Append("  ... and ").Append(result.CSharpErrors.Count - 20).Append(" more\n");
            }
            if (result.Stopped != null)
                text.Append("\nNot done: ").Append(result.Stopped).Append('\n');
            if (result.Left.Count > 0)
            {
                text.Append("\nLeft for you (").Append(result.Left.Count).Append(result.Left.Count == 1 ? " thing" : " things").Append("):\n");
                foreach (var left in result.Left)
                {
                    text.Append("  ").Append(name(left.Path)).Append(':').Append(string.Join(",", left.Lines)).Append(": ").Append(left.Id).Append(": ");
                    if (left.Lines.Count > 1)
                        text.Append(left.Cause != null ? $"caused by `{left.Cause}`, on {left.Lines.Count} lines: " : $"on {left.Lines.Count} lines: ");
                    text.Append(left.Message).Append('\n');
                }
            }
            if (result.Offered.Count > 0)
            {
                text.Append("\nOffered by your IDE, but not applied because each may change what the script does:\n");
                foreach (var offer in result.Offered)
                    text.Append("  ").Append(name(offer.Path)).Append(':').Append(offer.Line).Append(": ").Append(offer.Id).Append(": ").Append(offer.Title)
                        .Append(": ").Append(offer.Why).Append('\n');
            }
            if (!result.Changed && !result.AnythingLeft && result.Files.All(f => f.LeftAlone != null || !f.Changed))
                text.Append(result.Files.Any(f => f.LeftAlone == null) ? "\nNothing to do. These scripts are already simulated.\n" : "\nNothing to port.\n");
            return text.ToString();
        }

        static string Decode(byte[] bytes) => PortText.Read("", bytes).Text;

        // ---- JSON, for Unity's window: each file's bytes before as a digest and after as base64, its diff, the
        // changes, what is left and what is offered ----

        // `project`, where given, is the folder the paths are from (what `--apply` writes into); `more` is members of
        // the caller's own, each `,\n  "name": value`
        public static string Json(PortResult result, Func<string, string> name, string project = null, string more = null)
        {
            var json = new StringBuilder();
            json.Append('{');
            if (project != null)
                json.Append("\n  \"project\": ").Append(Q(project)).Append(',');
            json.Append("\n  \"files\": [");
            for (int i = 0; i < result.Files.Count; i++)
            {
                var f = result.Files[i];
                json.Append(i == 0 ? "\n" : ",\n").Append("    {");
                json.Append("\"path\": ").Append(Q(name(f.Path)));
                json.Append(", \"before\": ").Append(Q(Sha256(f.Before)));
                json.Append(", \"changed\": ").Append(f.Changed ? "true" : "false");
                if (f.LeftAlone != null)
                    json.Append(", \"leftAlone\": ").Append(Q(f.LeftAlone));
                if (f.BroughtIn != null)
                    json.Append(", \"broughtIn\": ").Append(Q(f.BroughtIn));
                if (f.Changed)
                {
                    json.Append(", \"after\": ").Append(Q(Convert.ToBase64String(f.After)));
                    json.Append(", \"diff\": ").Append(Q(Diff(Decode(f.Before), Decode(f.After), name(f.Path))));
                }
                json.Append(", \"changes\": [");
                for (int c = 0; c < f.Changes.Count; c++)
                {
                    var change = f.Changes[c];
                    json.Append(c == 0 ? "" : ", ").Append("{\"line\": ").Append(change.Line).Append(", \"step\": ").Append(Q(change.Step))
                        .Append(", \"what\": ").Append(Q(change.What)).Append(", \"why\": ").Append(Q(change.Why))
                        .Append(", \"changesWhoRuns\": ").Append(change.ChangesWhoRuns ? "true" : "false").Append('}');
                }
                json.Append("]}");
            }
            json.Append("\n  ],\n  \"left\": [");
            for (int i = 0; i < result.Left.Count; i++)
            {
                var l = result.Left[i];
                json.Append(i == 0 ? "\n" : ",\n").Append("    {\"path\": ").Append(Q(name(l.Path))).Append(", \"lines\": [").Append(string.Join(", ", l.Lines))
                    .Append("], \"id\": ").Append(Q(l.Id)).Append(", \"message\": ").Append(Q(l.Message));
                if (l.Cause != null)
                    json.Append(", \"cause\": ").Append(Q(l.Cause));
                json.Append('}');
            }
            json.Append("\n  ],\n  \"offered\": [");
            for (int i = 0; i < result.Offered.Count; i++)
            {
                var o = result.Offered[i];
                json.Append(i == 0 ? "\n" : ",\n").Append("    {\"path\": ").Append(Q(name(o.Path))).Append(", \"line\": ").Append(o.Line).Append(", \"id\": ").Append(Q(o.Id))
                    .Append(", \"title\": ").Append(Q(o.Title)).Append(", \"why\": ").Append(Q(o.Why)).Append('}');
            }
            json.Append("\n  ],\n  \"csharpErrors\": [");
            json.Append(string.Join(", ", result.CSharpErrors.Select(e =>
                "{\"path\": " + Q(name(e.Path)) + ", \"line\": " + e.Lines[0] + ", \"id\": " + Q(e.Id) + ", \"message\": " + Q(e.Message) + "}")));
            json.Append("]");
            if (result.Stopped != null)
                json.Append(",\n  \"stopped\": ").Append(Q(result.Stopped));
            if (more != null)
                json.Append(more);
            json.Append("\n}\n");
            return json.ToString();
        }

        public static string Quote(string s) => Q(s);

        public static string Sha256(byte[] bytes)
        {
            using var sha = System.Security.Cryptography.SHA256.Create();
            return string.Concat(sha.ComputeHash(bytes).Select(b => b.ToString("x2")));
        }

        static string Q(string s)
        {
            var q = new StringBuilder("\"");
            foreach (char c in s)
            {
                switch (c)
                {
                    case '"': q.Append("\\\""); break;
                    case '\\': q.Append("\\\\"); break;
                    case '\n': q.Append("\\n"); break;
                    case '\r': q.Append("\\r"); break;
                    case '\t': q.Append("\\t"); break;
                    default:
                        if (c < 0x20)
                            q.Append("\\u").Append(((int)c).ToString("x4"));
                        else
                            q.Append(c);
                        break;
                }
            }
            return q.Append('"').ToString();
        }

        // ---- A unified diff of two texts by their lines, three lines around each change ----

        public static string Diff(string before, string after, string path)
        {
            var a = Lines(before);
            var b = Lines(after);
            var script = Script(a, b);
            var text = new StringBuilder();
            text.Append("--- ").Append(path).Append('\n').Append("+++ ").Append(path).Append(" (ported)\n");
            const int around = 3;
            int i = 0;
            while (i < script.Count)
            {
                if (script[i].kind == ' ')
                {
                    i++;
                    continue;
                }
                // A hunk: from three lines before this change to three after the last change within reach
                int start = Math.Max(0, i - around), end = i;
                for (int j = i; j < script.Count; j++)
                {
                    if (script[j].kind != ' ')
                        end = j;
                    else if (j - end > around * 2)
                        break;
                }
                end = Math.Min(script.Count - 1, end + around);
                int aStart = script[start].a, bStart = script[start].b;
                int aCount = script.Skip(start).Take(end - start + 1).Count(s => s.kind != '+');
                int bCount = script.Skip(start).Take(end - start + 1).Count(s => s.kind != '-');
                text.Append("@@ -").Append(aStart + 1).Append(',').Append(aCount).Append(" +").Append(bStart + 1).Append(',').Append(bCount).Append(" @@\n");
                for (int j = start; j <= end; j++)
                    text.Append(script[j].kind).Append(script[j].text).Append('\n');
                i = end + 1;
            }
            return text.ToString();
        }

        // The lines of a text, their endings left out
        static List<string> Lines(string text)
        {
            var lines = text.Replace("\r\n", "\n").Split('\n').ToList();
            if (lines.Count > 0 && lines[lines.Count - 1].Length == 0)
                lines.RemoveAt(lines.Count - 1);
            return lines;
        }

        // The edit script from a to b, each line kept (' '), taken out ('-') or put in ('+'), with where it is in each:
        // the longest run of lines the two share, by Myers' greedy walk
        static List<(char kind, string text, int a, int b)> Script(List<string> a, List<string> b)
        {
            int n = a.Count, m = b.Count, max = n + m;
            var v = new int[2 * max + 2];
            var trace = new List<int[]>();
            int found = -1;
            for (int d = 0; d <= max && found < 0; d++)
            {
                trace.Add((int[])v.Clone());
                for (int k = -d; k <= d; k += 2)
                {
                    int x = k == -d || k != d && v[max + k - 1] < v[max + k + 1] ? v[max + k + 1] : v[max + k - 1] + 1;
                    int y = x - k;
                    while (x < n && y < m && a[x] == b[y])
                    {
                        x++;
                        y++;
                    }
                    v[max + k] = x;
                    if (x >= n && y >= m)
                    {
                        found = d;
                        break;
                    }
                }
            }
            // Back from the end, through each step's furthest reach
            var script = new List<(char, string, int, int)>();
            int cx = n, cy = m;
            for (int d = found; d > 0; d--)
            {
                var before = trace[d];
                int k = cx - cy;
                int prevK = k == -d || k != d && before[max + k - 1] < before[max + k + 1] ? k + 1 : k - 1;
                int px = before[max + prevK], py = px - prevK;
                while (cx > px && cy > py)
                {
                    cx--;
                    cy--;
                    script.Add((' ', a[cx], cx, cy));
                }
                if (cx == px)
                {
                    cy--;
                    script.Add(('+', b[cy], cx, cy));
                }
                else
                {
                    cx--;
                    script.Add(('-', a[cx], cx, cy));
                }
            }
            while (cx > 0 && cy > 0)
            {
                cx--;
                cy--;
                script.Add((' ', a[cx], cx, cy));
            }
            script.Reverse();
            return script;
        }
    }
}
