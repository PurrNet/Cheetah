// What purr-cs says of the C# it lowers: as text on stderr, or after `--messages json` as the objects purr itself
// says, one a line, which Godot's plugin reads in place of the text.

using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using Microsoft.CodeAnalysis;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    static bool saysJson;

    // The command with `--messages json` taken out of it, its end said. Null where it wasn't asked for
    static int? InJson(string[] args)
    {
        int at = Array.IndexOf(args, "--messages");
        if (at < 0)
            return null;
        if (at + 1 >= args.Length || args[at + 1] != "json")
        {
            Say("--messages takes json, like `purr-cs <folder> --messages json`");
            return 2;
        }
        saysJson = true;
        int code = Main(args.Where((_, i) => i != at && i != at + 1).ToArray());
        Console.Error.WriteLine("{\"event\":\"end\",\"result\":" + code + "}");
        return code;
    }

    // What purr-cs itself can't do, with no place
    static void Say(string text) => Say("error", null, default, null, saysJson ? text.TrimEnd(':') : text, "purr-cs: " + text);

    static void Say(LoweringDiagnostic diagnostic) =>
        Say(diagnostic.IsWarning ? "warning" : diagnostic.IsHint ? "info" : "error", diagnostic.Location.GetLineSpan().Path, diagnostic.Location.GetLineSpan(), diagnostic.Id, diagnostic.Summary, diagnostic.ToString());

    // C#'s own error
    static void Say(Diagnostic error) =>
        Say("error", error.Location.GetLineSpan().Path, error.Location.GetLineSpan(), error.Id, error.GetMessage(), error.ToString());

    static void Say(string severity, string file, FileLinePositionSpan at, string code, string text, string shown)
    {
        if (!saysJson)
        {
            Console.Error.WriteLine(shown);
            return;
        }
        var line = new StringBuilder("{\"event\":\"message\",\"severity\":\"").Append(severity).Append('"');
        if (code != null)
            Field(line, "code", code);
        if (!string.IsNullOrEmpty(file))
        {
            Field(line, "file", Path.GetFullPath(file).Replace('\\', '/'));
            line.Append(",\"line\":").Append(at.StartLinePosition.Line + 1).Append(",\"column\":").Append(at.StartLinePosition.Character + 1);
        }
        Field(line, "text", text);
        Field(line, "shown", shown);
        Console.Error.WriteLine(line.Append('}').ToString());
    }

    // `--messages json` over a folder whose C# is refused: every error the text has, each with its place whole and its
    // text, and the end. What's wrong, or null
    static string SaidInJson(string folder)
    {
        var arguments = new[] { "--host", "godot", folder };
        string[] Lines(string[] args, out int code)
        {
            var (error, output, written) = (Console.Error, Console.Out, new StringWriter());
            Console.SetError(written);
            Console.SetOut(TextWriter.Null);
            try
            {
                code = Main(args);
            }
            finally
            {
                Console.SetError(error);
                Console.SetOut(output);
                saysJson = false;
            }
            return written.ToString().Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries);
        }
        var text = Lines(arguments, out int plain);
        var said = Lines(arguments.Concat(new[] { "--messages", "json" }).ToArray(), out int code).Select(line => JsonDocument.Parse(line).RootElement).ToList();
        if (code != 1 || plain != 1 || said.Count < 2)
            return $"the refused C# ended with {plain} and {code}, and {said.Count} lines of JSON";
        if (said[said.Count - 1].GetProperty("event").GetString() != "end" || said[said.Count - 1].GetProperty("result").GetInt32() != 1)
            return "the last line isn't the end with its result";
        said.RemoveAt(said.Count - 1);
        var shown = string.Join("\n", said.Select(m => m.GetProperty("shown").GetString())).Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries);
        if (!shown.SequenceEqual(text))
            return "the messages' `shown` isn't what the text says";
        foreach (var message in said)
        {
            string file = message.GetProperty("file").GetString(), at = $"({message.GetProperty("line").GetInt32()},{message.GetProperty("column").GetInt32()})";
            if (message.GetProperty("severity").GetString() != "error" || !File.Exists(file) || file.Contains('\\')
                || !message.GetProperty("shown").GetString().Contains($"{at}: error {message.GetProperty("code").GetString()}: {message.GetProperty("text").GetString().Split('\n')[0]}"))
                return "a message isn't its text's: " + message;
        }
        return null;
    }

    // Everything past ASCII is escaped: what stderr's code page is doesn't matter then
    static void Field(StringBuilder line, string name, string value)
    {
        line.Append(",\"").Append(name).Append("\":\"");
        foreach (char c in value)
        {
            if (c == '"' || c == '\\')
                line.Append('\\').Append(c);
            else if (c == '\n')
                line.Append("\\n");
            else if (c < ' ' || c > '~')
                line.Append("\\u").Append(((int)c).ToString("x4"));
            else
                line.Append(c);
        }
        line.Append('"');
    }
}
