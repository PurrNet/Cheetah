using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.Compilation;
using UnityEngine;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // A hint of the game's C# that the game's schedule holds: what a line costs (it keeps a method on one thread)
    // and what to write instead, at the C# line, in C#'s words.
    public struct PurrHint
    {
        public string id;          // PCS0900
        public string file;        // The C# file by its path in the project
        public int line, column;   // From 1
        public string[] methods;   // The methods the schedule keeps on one thread for it, by their C# names
        public string message;

        public override string ToString()
        {
            return $"{file}({line},{column}): hint {id}: {message}";
        }
    }

    // The thread hints of the game's C#, held to the schedule of the game the editor built.
    //
    // The lowering says of a line "this keeps the method on one thread", and for some lines only the whole game
    // decides whether that is so (`transform.position` written by an entity that can be under a parent): the
    // analyzer reports none of those in Unity's compile, and writes them all beside the Purr
    // (Library/Purr/csharp/<assembly>.purr.hints). purrc holds each to the schedule of the game it builds
    // (compiler/src/schedule_text.c) and writes those that hold into Library/Purr/schedule.json, with a mark at the end of
    // the method's line, which the Schedule window shows. This says them in the Console after each build, at the C# file,
    // line and column. What the schedule frees is said nowhere.
    //
    // In the Console a hint is a warning of Unity's compiler kind, the one entry that carries a file, a line and a
    // column, opens them on a double click and can be taken away again; it is no error, stops nothing, and is not
    // counted among what a build says needs fixing (PurrBuild.Messages). Each is an entry of its own: put there by
    // the build that first finds it held, left alone by every build that finds it still held at the same place
    // (so a build says nothing new of it, and one the developer cleared stays cleared), and taken away by the build
    // that finds it fixed, freed or moved. A Console set to clear itself as Unity compiles loses them all at each
    // compile, held or not: those are said again after it (CompileBegan).
    public static class PurrHints
    {
        const string SaidKey = "PurrNet.Cheetah.Hints";            // The hints the Console has entries of, each by its key
        const string MistakesKey = "PurrNet.Cheetah.HintMistakes"; // The lowering's mistakes said since the editor opened
        const string ClearedKey = "PurrNet.Cheetah.HintsCleared";  // Unity cleared the Console as a compile began, since they were said
        const char Separator = '\u001e';

        static List<PurrHint> held;
        static List<string> contradicted = new List<string>();

        /// <summary>The performance hints of the last build.</summary>
        public static IReadOnlyList<PurrHint> Held
        {
            get
            {
                if (held == null) Took(PurrScheduleFile.Read());
                return held;
            }
        }

        /// <summary>Hints that the last build's schedule contradicts.</summary>
        public static IReadOnlyList<string> Contradicted
        {
            get
            {
                _ = Held;
                return contradicted;
            }
        }

        // The hints of a build's schedule (none with no schedule). What the C# alone decides the compile reported, and the
        // IDE shows: only what was asked of the schedule is the editor's to say.
        static void Took(PurrScheduleFile schedule)
        {
            held = (schedule?.hints ?? Array.Empty<PurrScheduleFile.Hint>()).Where(hint => hint.asked).Select(hint => new PurrHint
            {
                id = hint.id, file = hint.file, line = hint.line, column = hint.column, message = hint.message, methods = hint.methods,
            }).ToList();
            contradicted = (schedule?.mistakes ?? Array.Empty<PurrScheduleFile.Hint>()).Select(hint =>
                $"{hint.file}({hint.line},{hint.column}): {hint.id} says `{string.Join("`, `", hint.methods)}` is kept on one thread, but the schedule says `{string.Concat(hint.methods.Take(1))} {hint.schedule}`").ToList();
        }

        // Where the last compile wrote each hint, of every assembly, as an entry's key begins (Key)
        static HashSet<string> Written()
        {
            var places = new HashSet<string>();
            var folder = Path.Combine(PurrSettings.ProjectFolder, PurrCSharp.Folder);
            foreach (var file in Directory.Exists(folder) ? Directory.GetFiles(folder, "*.purr.hints") : Array.Empty<string>())
            {
                try
                {
                    foreach (var line in File.ReadAllLines(file))
                    {
                        var parts = line.Split('\t'); // asks or says, the hint, its file, line and column, ...
                        if (parts.Length > 4) places.Add($"{parts[1]}|{PurrSchedule.InProject(parts[2])}|{parts[3]}|{parts[4]}|");
                    }
                }
                catch (Exception)
                {
                    // Being written by a compile, whose build reads it again
                }
            }
            return places;
        }

        // What an entry of the Console is of: the hint and its place, so one that moved is another
        static string Key(PurrHint hint)
        {
            return $"{hint.id}|{hint.file}|{hint.line}|{hint.column}|{string.Join(",", hint.methods)}|{hint.message}";
        }

        // An entry's own identifier, by which it alone is taken away: of the key's text, the same in every session,
        // and never one the build's own messages go by (PurrBuild.ConsoleIdentifier, WarningsIdentifier)
        internal static int Identifier(string key)
        {
            unchecked
            {
                var hash = 2166136261u;
                foreach (var letter in key) hash = (hash ^ letter) * 16777619u;
                return (int)(0x50000000u | (hash & 0x0fffffffu));
            }
        }

        static string[] Kept(string key)
        {
            var text = SessionState.GetString(key, "");
            return text.Length == 0 ? Array.Empty<string>() : text.Split(Separator);
        }

        /// <summary>The hints as they were logged in the Console.</summary>
        public static IReadOnlyList<string> Said => Kept(SaidKey).Select(entry => entry.Substring(entry.IndexOf('\n') + 1)).ToArray();

        // The scripts loaded, so a compile may have written the hints again: an entry whose hint is no longer at
        // its place goes now, and not only with the build that follows the compile (a project that builds only
        // before Play would keep it at a line that moved). Nothing is read where nothing was said.
        [InitializeOnLoadMethod]
        static void Loaded()
        {
            if (PurrSettings.OnlyReads) return;
            CompilationPipeline.compilationStarted += CompileBegan;
            CompilationPipeline.compilationFinished += CompileEnded;
            if (SessionState.GetString(SaidKey, "").Length == 0) return;
            EditorApplication.delayCall += () => Built(false);
        }

        // Unity clears the Console as each compile of its own begins where the Console is set to (its Clear menu's
        // Clear on Recompile, each user's own setting): the entries go with all else there, though their hints hold,
        // and a hint said once would be gone for good at the first compile. The compile's start says so here, after
        // the clear (EditorCompilation.CompileScriptsWithSettings makes both), and what still holds is said again
        // once the compile has ended or the scripts have loaded (Built). Where the Console keeps its entries through
        // a compile nothing is marked, and one the developer cleared stays cleared. (A player's build compiles too,
        // and Unity clears nothing for it.) What the build itself said goes the same way (PurrBuild.CompileBegan).
        internal static void CompileBegan(object compile)
        {
            if (SessionState.GetString(SaidKey, "").Length == 0 || BuildPipeline.isBuildingPlayer || !PurrBuild.ClearsOnRecompile) return;
            SessionState.SetBool(ClearedKey, true);
        }

        // (after Unity's own messages of the compile; where the scripts load first, their load says them: Loaded)
        static void CompileEnded(object compile)
        {
            if (!SessionState.GetBool(ClearedKey, false)) return;
            EditorApplication.delayCall += () =>
            {
                if (SessionState.GetBool(ClearedKey, false)) Built(false);
            };
        }

        // A build ended: with `built`, the game is the one the hints files and the schedule are of, and the hints
        // are held to it again. One that failed left no schedule, and decides nothing: an entry stays while the
        // compile's files still have its hint at its place, so none is left at a line that moved.
        internal static void Built(bool built)
        {
            var schedule = built ? PurrScheduleFile.Read() : null;
            var entries = new List<string>(); // Each `key \n text`
            if (schedule != null)
            {
                Took(schedule);
                foreach (var hint in held) entries.Add(Key(hint) + "\n" + Text(hint));
                // The IDEs' analysis is handed the same schedule, and holds the same hints to it (PurrIde)
                PurrIde.Built(schedule);
            }
            else
            {
                // (the methods and the message are the key's too, and they are the entry's own as it was said)
                var still = Written();
                foreach (var entry in Kept(SaidKey))
                {
                    var key = entry.Substring(0, entry.IndexOf('\n'));
                    if (still.Any(prefix => key.StartsWith(prefix, StringComparison.Ordinal))) entries.Add(entry);
                }
                held = held?.Where(hint => entries.Any(entry => entry.StartsWith(Key(hint) + "\n", StringComparison.Ordinal))).ToList();
            }
            var before = new HashSet<string>(Kept(SaidKey));
            var now = new HashSet<string>(entries);
            // Unity cleared the Console since they were said (CompileBegan): each that still holds is said again,
            // once (taken away first, should the Console have kept it after all)
            var cleared = SessionState.GetBool(ClearedKey, false);
            SessionState.EraseBool(ClearedKey);
            foreach (var entry in before)
            {
                if (cleared || !now.Contains(entry)) PurrBuild.RemoveLocated(Identifier(entry.Substring(0, entry.IndexOf('\n'))));
            }
            foreach (var entry in entries)
            {
                if (!cleared && before.Contains(entry)) continue;
                // (the place is the key's: after a load of the scripts no hint is at hand, only what was said)
                var key = entry.Substring(0, entry.IndexOf('\n'));
                var text = entry.Substring(key.Length + 1);
                var place = key.Split(new[] { '|' }, 5); // id|file|line|column|...
                var file = place.Length > 1 ? place[1] : "";
                int line = 0, column = 0;
                if (place.Length > 3)
                {
                    int.TryParse(place[2], out line);
                    int.TryParse(place[3], out column);
                }
                if (PurrBuild.LogLocated(text, file, line, column, false, Identifier(key))) continue;
                // This Unity has no entry with a place that can be taken away: said once, a warning as the entry is
                Debug.LogFormat(LogType.Warning,LogOption.NoStacktrace, AssetDatabase.LoadMainAssetAtPath(file), "{0}", text);
            }
            SessionState.SetString(SaidKey, string.Join(Separator.ToString(), entries));
            Mistakes();
        }

        // The Console's text of a hint: where it is, what it costs and what to write, and where the schedule says why
        static string Text(PurrHint hint)
        {
            return hint + (hint.methods.Length == 0 ? "" : $"\n(See `{hint.methods[0]}` in Tools > PurrNet Cheetah > Schedule)");
        }

        // The lowering's mistakes are said once each since the editor opened, as warnings that ask for a report:
        // nothing in the game's code is wrong, and nobody but the developer who meets one can tell us
        static void Mistakes()
        {
            if (contradicted.Count == 0) return;
            var told = new HashSet<string>(Kept(MistakesKey));
            foreach (var mistake in contradicted)
            {
                if (!told.Add(mistake)) continue;
                var file = mistake.Substring(0, Math.Max(0, mistake.IndexOf('(')));
                Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, AssetDatabase.LoadMainAssetAtPath(file), "{0}",
                    "purr: " + mistake + ".\nThis is a bug in PurrNet Cheetah, not in your code. Report it with this message.");
            }
            SessionState.SetString(MistakesKey, string.Join(Separator.ToString(), told));
        }
    }
}
