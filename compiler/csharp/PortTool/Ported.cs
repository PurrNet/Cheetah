// The port of the scripts chosen, assembly by assembly as Unity compiles them, said as text or JSON, and written
// with --write: each file only where it is on disk as it was read, so an edit made while the porter worked is never
// lost (said, and the file left as it is now).

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.IO;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp.Porting;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    static class Ported
    {
        public static int Run(UnityProject unity, List<Chosen> chosen, bool write, bool json)
        {
            var merged = new PortResult();
            foreach (var group in chosen.Where(c => c.Compile != null).GroupBy(c => c.Compile).OrderBy(g => g.Key.Assembly, StringComparer.Ordinal))
            {
                var result = Porter.Port(Request(unity, group.Key, group.ToList()));
                merged.Files.AddRange(result.Files);
                merged.Left.AddRange(result.Left);
                merged.Offered.AddRange(result.Offered);
                merged.CSharpErrors.AddRange(result.CSharpErrors);
                if (result.Stopped != null)
                    merged.Stopped = merged.Stopped == null ? result.Stopped : merged.Stopped + "; " + result.Stopped;
                merged.Lowerings += result.Lowerings;
            }
            foreach (var c in chosen.Where(c => c.Compile == null))
            {
                var bytes = File.ReadAllBytes(c.Full);
                merged.Files.Add(new PortFile
                {
                    Path = c.Path, Before = bytes, After = bytes,
                    LeftAlone = "Unity hasn't compiled it into an editor assembly. Let Unity compile and fix any compile errors, then port it.",
                });
            }

            int code = merged.AnythingLeft ? Program.PortedWithLeft : merged.Changed ? Program.PortedClean : Program.NothingToDo;
            var written = new List<string>();
            var notWritten = new List<string>();
            if (write)
            {
                foreach (var file in merged.Files.Where(f => f.Changed))
                {
                    if (Applied.Write(unity.Full(file.Path), file.Before, file.After))
                        written.Add(file.Path);
                    else
                        notWritten.Add(file.Path);
                }
                if (notWritten.Count > 0)
                    code = Program.Failed;
            }

            Func<string, string> name = p => p;
            if (json)
            {
                var more = new StringBuilder();
                more.Append(",\n  \"code\": ").Append(code);
                if (write)
                    more.Append(",\n  \"written\": [").Append(string.Join(", ", written.Select(Porter.Quote))).Append(']')
                        .Append(",\n  \"notWritten\": [").Append(string.Join(", ", notWritten.Select(Porter.Quote))).Append(']');
                Console.Out.Write(Porter.Json(merged, name, unity.Root, more.ToString()));
                return code;
            }
            var text = new StringBuilder(Porter.Say(merged, name, diff: true));
            if (write)
            {
                if (written.Count > 0)
                    text.Append("\nWritten: ").Append(string.Join(", ", written)).Append('\n');
                foreach (var path in notWritten)
                    text.Append("\nNot written: ").Append(path).Append(Applied.ChangedOnDisk).Append('\n');
            }
            else if (merged.Changed)
                text.Append("\nNothing was written. Run it again with `--write` to write these changes.\n");
            Console.Out.Write(text.ToString());
            return code;
        }

        // One assembly's port: its scripts as Unity's compile lists them, each read now, the chosen ones marked, and
        // the rest compiled beside them as they are
        static PortRequest Request(UnityProject unity, Compile compile, List<Chosen> chosen)
        {
            var version = LanguageVersion.CSharp9;
            if (compile.LangVersion != null && !LanguageVersionFacts.TryParse(compile.LangVersion, out version))
                version = LanguageVersion.CSharp9;
            var request = new PortRequest
            {
                Assembly = compile.Assembly,
                Root = unity.Root + "/",
                InProject = true,
                Parse = new CSharpParseOptions(version, preprocessorSymbols: compile.Defines),
                Options = Porter.DefaultOptions.WithAllowUnsafe(compile.Unsafe),
            };
            foreach (var reference in compile.References)
            {
                if (!File.Exists(reference.Path))
                    continue;
                var aliases = reference.Alias == null ? ImmutableArray<string>.Empty : ImmutableArray.Create(reference.Alias);
                request.References.Add(MetadataReference.CreateFromFile(reference.Path, new MetadataReferenceProperties(aliases: aliases)));
            }
            var picked = chosen.ToDictionary(c => c.Path, c => c.Named);
            foreach (var source in compile.Sources)
            {
                string full = unity.Full(source);
                if (!File.Exists(full))
                    continue; // Taken out since Unity compiled: Unity's next compile won't have it either
                bool isChosen = picked.TryGetValue(source, out bool named);
                request.Sources.Add(new PortSource(source, File.ReadAllBytes(full), isChosen, isChosen && named));
            }
            return request;
        }
    }
}
