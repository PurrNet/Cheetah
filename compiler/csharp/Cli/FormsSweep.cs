// purr-cs <folder>... --apply-forms (and `--tests <folder> --apply-forms`, which writes each folder's expected files
// with it): each marked Unity message the lowering says PCS0584 of is written in its own form by the error's quick fix
// (CodeFixes/FixOffers.cs, FormChanges), in its file, and the game is lowered again, until none is said. A line whose
// `// expect:` names PCS0584 is a test of the error and is left. A file keeps its bytes but for the fix's changes: its
// byte order mark and its line endings.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;
using PurrNet.Cheetah.CSharp.CodeFixes;

static class FormsSweep
{
    const string Said = "PCS0584";

    // Writes the form of the first message said of each file, and says how many files changed
    public static int Apply(IReadOnlyList<LoweringDiagnostic> diagnostics)
    {
        int written = 0;
        var said = diagnostics.Where(d => d.Id == Said && d.Location.SourceTree != null)
            .GroupBy(d => d.Location.SourceTree.FilePath, StringComparer.Ordinal);
        foreach (var file in said)
        {
            var bytes = File.ReadAllBytes(file.Key);
            bool mark = bytes.Length >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF;
            var text = new UTF8Encoding(false).GetString(bytes, mark ? 3 : 0, bytes.Length - (mark ? 3 : 0));
            var tree = CSharpSyntaxTree.ParseText(text, new CSharpParseOptions(LanguageVersion.Preview), path: file.Key);
            var lines = tree.GetText().Lines;
            foreach (var d in file.OrderBy(d => d.Location.SourceSpan.Start))
            {
                // A test of the error itself: `[On<Events.Spawned>] void Start() { } // expect: PCS0584`
                string line = lines[lines.GetLineFromPosition(d.Location.SourceSpan.Start).LineNumber].ToString();
                int expect = line.IndexOf("// expect:", StringComparison.Ordinal);
                if (expect >= 0 && line.IndexOf(Said, expect, StringComparison.Ordinal) >= 0)
                    continue;
                var offer = FixOffers.For(d.Id, d.Message, d.Location.SourceSpan, tree.GetRoot(), () => null).FirstOrDefault(o => o.Key == Said + ":form");
                if (offer == null)
                {
                    Console.Error.WriteLine($"purr-cs: --apply-forms: no form is offered for {d}");
                    continue;
                }
                var formed = offer.Apply().ToFullString();
                File.WriteAllBytes(file.Key, (mark ? new byte[] { 0xEF, 0xBB, 0xBF } : new byte[0]).Concat(new UTF8Encoding(false).GetBytes(formed)).ToArray());
                Console.Error.WriteLine($"purr-cs: --apply-forms: {d.Location.GetLineSpan().Path}:{d.Location.GetLineSpan().StartLinePosition.Line + 1}: {offer.Title}");
                written++;
                break;
            }
        }
        return written;
    }
}
