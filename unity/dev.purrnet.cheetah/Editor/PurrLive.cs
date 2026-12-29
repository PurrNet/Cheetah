using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEditor.Compilation;
using UnityEngine;
using PurrNet.Cheetah.Kept;

namespace PurrNet.Cheetah.Editor
{
    // Simulated C# changed while a match plays. Unity compiles a changed script when Play ends, as its user set it or as
    // the package holds its reload (PurrBuild.HoldScripts); until then the simulation would run the code it was built
    // from. This runs Unity's own compiler for the script's assembly as Unity's compile last ran it
    // (PurrSideCompile, with the same options but for where its files go), so the package's analyzer lowers the
    // assembly's simulated code as it does in Unity's compile. What it lowered is copied to Library/Purr/csharp, where
    // the editor's build (PurrBuild) takes it into the match that plays. Nothing Unity
    // loaded is touched: its assemblies, the methods its post-processor renamed and the C# purr wrote of the
    // game's types are Unity's last compile's until Play ends, where Unity compiles the same sources itself and loads them.
    //
    // So only what those don't know of may go in: the code of the simulated methods there were. What the lowering
    // says of the assembly but its code (its simulated classes' fields, methods and commands, and every type it
    // declares) has to be what it was when the scripts last loaded; a change to any of it waits for Play's end, with
    // a line saying what and why, and the lowered files stay as they are so the rest of the game still builds. A save
    // that changes no simulated code says that it waits too.
    //
    // What a compile here lowered goes with the Play it was for. Unity's build compiles an assembly again where
    // its scripts are other than at its last compile, and knows nothing of the lowered files, which its compiler
    // writes on the side: left as a compile here wrote them, they would be the lowering of bytes Unity never
    // compiled, and stay so where the scripts are put back as Unity last compiled them (nothing then compiles). So
    // when Play ends the files are again those of the assemblies Unity has (PurrCSharp.TakeKept), and Unity's compile of
    // what changed, which starts then, lowers it itself. (Unity 7 compiles in Play too, and loads it after: PurrLiveHold.)
    // An editor that ended while it played leaves PurrLiveHold's mark to the next one, which does the same.
    public static class PurrLive
    {
        sealed class MethodFact
        {
            public string Identity;
            public string Class;
            public string Method;
        }

        // What Unity's last compile lowered of an assembly, as the scripts that are loaded were made with
        sealed class Lowered
        {
            public byte[] purr, facts;
            public string shape;     // The Purr but for its code (Shape)
            public string told;      // The loaded-assembly-relevant facts (Told)
            public Dictionary<string, string> parts; // Per-identity canonical facts, for naming what changed
            public List<MethodFact> methods;         // Simulated methods listed in identities.json
        }

        const int ConsoleIdentifier = 0x7075726c; // Its C# errors in the Console, apart from the build's
        const string TaskName = "PurrNet Cheetah: C#";
        const int LimitSeconds = 120;

        static readonly Dictionary<string, Lowered> loaded = new Dictionary<string, Lowered>(); // By assembly, as Play found them
        static readonly HashSet<string> pending = new HashSet<string>();   // Assemblies with a script that changed
        static readonly Dictionary<string, string> waits = new Dictionary<string, string>(); // Assemblies whose change waits for Play's end, and why
        static readonly Dictionary<string, string> structural = new Dictionary<string, string>(); // ...a script added, moved or removed
        static readonly Dictionary<string, HashSet<string>> scripts = new Dictionary<string, HashSet<string>>(); // The scripts that changed, by assembly
        static readonly Dictionary<string, SortedSet<string>> saved = new Dictionary<string, SortedSet<string>>(); // ...since it was last compiled here
        static SortedSet<string> savedNow; // ...and that the compile under way, or the last one, is of
        static bool failed; // The compile before it had errors
        static double pendingAt;
        static PurrSideCompile running;
        static string compiling;
        static int task = -1;

        /// <summary>Whether a script change is being compiled for the running match.</summary>
        public static bool Compiling => running != null;

        /// <summary>How many times scripts were compiled for a running match since they loaded.</summary>
        public static int Compiles { get; private set; }

        /// <summary>How long the last of those compiles took, in seconds.</summary>
        public static double LastSeconds { get; private set; }

        /// <summary>Whether the last of those compiles had C# errors. The match keeps running the old code.</summary>
        public static bool HasErrors { get; private set; }

        static readonly List<PurrMessage> errors = new List<PurrMessage>();

        /// <summary>The errors of the last of those compiles.</summary>
        public static IReadOnlyList<PurrMessage> Errors => errors;

        /// <summary>Assemblies whose changes wait until Play ends, and what changed in each.</summary>
        public static IReadOnlyDictionary<string, string> Waiting => waits;

        static string Project => PurrSettings.ProjectFolder;
        static string LoweredFolder => Path.Combine(Project, PurrCSharp.Folder);

        // As the scripts load, outside Play: an editor that ended while it played left what a compile here lowered,
        // which may be of scripts that are no longer so
        internal static void Recover()
        {
            if (!EditorApplication.isPlayingOrWillChangePlaymode) Release();
        }

        // The lowered files are again those of the assemblies Unity has: what was lowered here goes with the Play it was for
        static void Release()
        {
            if (!PurrLiveHold.On) return;
            PurrLiveHold.Release();
            PurrCSharp.Check();
        }

        // Unity imported, moved or deleted scripts while the game plays
        internal static void Scripts(string[] imported, string[] deleted, string[] moved, string[] movedFrom)
        {
            foreach (var path in imported) Script(path, null);
            foreach (var path in deleted) Script(path, "was removed");
            foreach (var path in moved) Script(path, "was moved");
            foreach (var path in movedFrom) Script(path, "was moved");
        }

        static void Script(string path, string structure)
        {
            if (!path.EndsWith(".cs", StringComparison.OrdinalIgnoreCase)) return;
            var dll = CompilationPipeline.GetAssemblyNameFromScriptPath(path);
            if (string.IsNullOrEmpty(dll)) return;
            var assembly = Path.GetFileNameWithoutExtension(dll);
#if UNITY_MSBUILD_ENABLED
            // Whatever the assembly: Unity 7 compiles it now, and those that use it
            if (PurrBuild.ScriptsCompileAfterPlay) PurrLiveHold.Hold();
#endif
            if (!PurrSettings.instance.lowerWhilePlaying) return;
            if (Array.IndexOf(PurrCSharp.PackageAssemblies, assembly) >= 0) return;
            // An assembly with no simulated code is Unity's alone, as it was: its scripts load when Unity loads them
            if (!File.Exists(Path.Combine(LoweredFolder, assembly + ".purr")))
            {
                if (structure == null && PurrBuild.ScriptsCompileAfterPlay && PurrNet.Cheetah.Unity.PurrRunner.current != null)
                    Later($"{path} waits until Play ends, because {assembly} has no simulated code");
                return;
            }
            Keep(assembly);
            if (structure != null) structural[assembly] = $"{path} {structure}";
            else
            {
                if (!scripts.TryGetValue(assembly, out var changed)) scripts[assembly] = changed = new HashSet<string>();
                changed.Add(path);
                if (!saved.TryGetValue(assembly, out var since)) saved[assembly] = since = new SortedSet<string>(StringComparer.Ordinal);
                since.Add(path);
            }
            pending.Add(assembly);
            pendingAt = EditorApplication.timeSinceStartup;
        }

        static byte[] ReadOrNone(string path)
        {
            try
            {
                return File.Exists(path) ? File.ReadAllBytes(path) : null;
            }
            catch (IOException)
            {
                return null;
            }
        }

        static Lowered Read(string folder, string assembly)
        {
            var at = Path.Combine(folder, assembly);
            var read = new Lowered
            {
                purr = ReadOrNone(at + ".purr"), facts = ReadOrNone(at + ".identities.json"),
            };
            read.shape = read.purr == null ? null : Shape(Encoding.UTF8.GetString(read.purr));
            if (read.facts == null)
            {
                read.told = "";
                read.parts = new Dictionary<string, string>();
                read.methods = new List<MethodFact>();
            }
            else
            {
                read.told = ParseFacts(Encoding.UTF8.GetString(read.facts), out read.parts, out read.methods);
            }
            return read;
        }

        // The first time one of an assembly's scripts changes in a Play, before anything compiles it: what is there
        // is what Unity's last compile lowered, which the loaded scripts were made with
        static void Keep(string assembly)
        {
            if (!loaded.ContainsKey(assembly)) loaded[assembly] = Read(LoweredFolder, assembly);
        }

        // What the lowering says of an assembly's simulated classes (<assembly>.identities.json) that the loaded C#
        // assembly depends on: class names/bases/interfaces, fields (types/kinds/local uses), commands, shown lines,
        // views, statics, shapes, enums and data. Simulated methods ("methods") and bake-only facts ("transform",
        // "requires", "touches", "tags", "layers", etc.) are omitted so adding/renaming/removing [Simulate]/[On<T>]
        // methods or helper methods hot-reloads without waiting for Play's end.
        internal static string Told(string facts)
        {
            return ParseFacts(facts, out _, out _);
        }

        static readonly string[] KeptTopKeys =
        {
            "version", "assembly", "identities", "shapes", "enums", "data", "sampler"
        };

        static readonly HashSet<string> KeptIdentityKeys = new HashSet<string>(StringComparer.Ordinal)
        {
            "name", "class", "base", "interfaces", "fields", "commands", "shown", "views", "statics"
        };

        static string ParseFacts(string facts, out Dictionary<string, string> parts, out List<MethodFact> methods)
        {
            parts = new Dictionary<string, string>(StringComparer.Ordinal);
            methods = new List<MethodFact>();
            try
            {
                var root = new MiniJson(facts).Value() as Dictionary<string, object>;
                if (root == null) return facts;
                var canonical = new StringBuilder();
                canonical.Append('{');
                var firstTop = true;
                foreach (var key in KeptTopKeys)
                {
                    if (!root.TryGetValue(key, out var val)) continue;
                    if (!firstTop) canonical.Append(',');
                    firstTop = false;
                    WriteJsonString(canonical, key);
                    canonical.Append(':');
                    if (key == "identities" && val is List<object> idList)
                    {
                        canonical.Append('[');
                        for (var i = 0; i < idList.Count; i++)
                        {
                            if (i > 0) canonical.Append(',');
                            if (idList[i] is Dictionary<string, object> idObj)
                            {
                                var idName = idObj.TryGetValue("name", out var n) ? n as string : null;
                                var idClass = idObj.TryGetValue("class", out var c) ? c as string : null;
                                if (idName != null && idClass != null && idObj.TryGetValue("methods", out var mVal) && mVal is List<object> mList)
                                {
                                    foreach (var item in mList)
                                    {
                                        if (item is Dictionary<string, object> mObj && mObj.TryGetValue("method", out var mn) && mn is string methodName)
                                            methods.Add(new MethodFact { Identity = idName, Class = idClass, Method = methodName });
                                    }
                                }
                                var idBuilder = new StringBuilder();
                                WriteFilteredObject(idBuilder, idObj, KeptIdentityKeys);
                                var idText = idBuilder.ToString();
                                if (idName != null) parts[idName] = idText;
                                canonical.Append(idText);
                            }
                            else
                            {
                                WriteCanonical(canonical, idList[i]);
                            }
                        }
                        canonical.Append(']');
                    }
                    else
                    {
                        WriteCanonical(canonical, val);
                    }
                }
                canonical.Append('}');
                return canonical.ToString();
            }
            catch (FormatException)
            {
                return facts;
            }
        }

        static void WriteFilteredObject(StringBuilder o, Dictionary<string, object> obj, HashSet<string> allowed)
        {
            o.Append('{');
            var first = true;
            var keys = new List<string>(obj.Keys);
            keys.Sort(StringComparer.Ordinal);
            foreach (var key in keys)
            {
                if (!allowed.Contains(key)) continue;
                if (!first) o.Append(',');
                first = false;
                WriteJsonString(o, key);
                o.Append(':');
                WriteCanonical(o, obj[key]);
            }
            o.Append('}');
        }

        static void WriteCanonical(StringBuilder o, object val)
        {
            switch (val)
            {
            case null:
                o.Append("null");
                break;
            case bool b:
                o.Append(b ? "true" : "false");
                break;
            case double d:
                o.Append(d.ToString("R", CultureInfo.InvariantCulture));
                break;
            case string s:
                WriteJsonString(o, s);
                break;
            case List<object> list:
                o.Append('[');
                for (var i = 0; i < list.Count; i++)
                {
                    if (i > 0) o.Append(',');
                    WriteCanonical(o, list[i]);
                }
                o.Append(']');
                break;
            case Dictionary<string, object> obj:
                o.Append('{');
                var first = true;
                var keys = new List<string>(obj.Keys);
                keys.Sort(StringComparer.Ordinal);
                foreach (var key in keys)
                {
                    // Source line/file locations move whenever code above them is edited and don't affect loaded scripts
                    if (key == "line" || key == "file") continue;
                    if (!first) o.Append(',');
                    first = false;
                    WriteJsonString(o, key);
                    o.Append(':');
                    WriteCanonical(o, obj[key]);
                }
                o.Append('}');
                break;
            }
        }

        static void WriteJsonString(StringBuilder o, string s)
        {
            o.Append('"');
            for (var i = 0; i < s.Length; i++)
            {
                var c = s[i];
                if (c == '"' || c == '\\') o.Append('\\').Append(c);
                else if (c == '\n') o.Append("\\n");
                else if (c == '\r') o.Append("\\r");
                else if (c == '\t') o.Append("\\t");
                else o.Append(c);
            }
            o.Append('"');
        }

        // Minimal JSON reader for <assembly>.identities.json
        sealed class MiniJson
        {
            readonly string text;
            int at;

            public MiniJson(string text) { this.text = text; }

            public object Value()
            {
                Blank();
                if (at >= text.Length) throw new FormatException("unexpected end");
                var c = text[at];
                if (c == '{') return Object();
                if (c == '[') return Array();
                if (c == '"') return String();
                if (Word("true")) return true;
                if (Word("false")) return false;
                if (Word("null")) return null;
                var start = at;
                while (at < text.Length && (char.IsDigit(text[at]) || text[at] == '-' || text[at] == '+' || text[at] == '.' || text[at] == 'e' || text[at] == 'E')) at++;
                if (at == start) throw new FormatException("unexpected char");
                return double.Parse(text.Substring(start, at - start), CultureInfo.InvariantCulture);
            }

            bool Word(string w)
            {
                if (at + w.Length > text.Length || string.CompareOrdinal(text, at, w, 0, w.Length) != 0) return false;
                at += w.Length;
                return true;
            }

            void Blank()
            {
                while (at < text.Length && char.IsWhiteSpace(text[at])) at++;
            }

            void Take(char c)
            {
                Blank();
                if (at >= text.Length || text[at] != c) throw new FormatException("missing char");
                at++;
            }

            bool Next(char close)
            {
                Blank();
                if (at < text.Length && text[at] == close) { at++; return false; }
                return true;
            }

            Dictionary<string, object> Object()
            {
                var made = new Dictionary<string, object>(StringComparer.Ordinal);
                var first = true;
                Take('{');
                while (Next('}'))
                {
                    if (!first) Take(',');
                    first = false;
                    Blank();
                    var key = String();
                    Take(':');
                    made[key] = Value();
                }
                return made;
            }

            List<object> Array()
            {
                var made = new List<object>();
                Take('[');
                while (Next(']'))
                {
                    if (made.Count > 0) Take(',');
                    made.Add(Value());
                }
                return made;
            }

            string String()
            {
                Take('"');
                var made = new StringBuilder();
                while (true)
                {
                    if (at >= text.Length) throw new FormatException("unterminated string");
                    var c = text[at++];
                    if (c == '"') return made.ToString();
                    if (c != '\\') { made.Append(c); continue; }
                    if (at >= text.Length) throw new FormatException("unterminated escape");
                    c = text[at++];
                    switch (c)
                    {
                    case 'n': made.Append('\n'); break;
                    case 't': made.Append('\t'); break;
                    case 'r': made.Append('\r'); break;
                    case 'b': made.Append('\b'); break;
                    case 'f': made.Append('\f'); break;
                    case 'u':
                        if (at + 4 > text.Length) throw new FormatException("short unicode escape");
                        made.Append((char)int.Parse(text.Substring(at, 4), NumberStyles.HexNumber, CultureInfo.InvariantCulture));
                        at += 4;
                        break;
                    default: made.Append(c); break;
                    }
                }
            }
        }

        // Where a string that starts at `at` ends (after its closing quote), or -1. `holes`: an interpolated one, whose
        // { } hold code, which may hold strings of its own.
        static int SkipString(string text, int at, bool holes)
        {
            for (var i = at + 1; i < text.Length; i++)
            {
                var c = text[i];
                if (c == '\\') i++;
                else if (c == '"') return i + 1;
                else if (holes && c == '{')
                {
                    if (i + 1 < text.Length && text[i + 1] == '{') i++;
                    else
                    {
                        i = SkipCode(text, i + 1, '}');
                        if (i < 0) return -1;
                        i--;
                    }
                }
            }
            return -1;
        }

        // Where code that starts at `at` meets the `close` that ends it (after it), strings, comments and nested
        // brackets passed over, or -1 where it never does
        static int SkipCode(string text, int at, char close)
        {
            for (var i = at; i < text.Length; i++)
            {
                var c = text[i];
                if (c == close) return i + 1;
                if (c == '"') i = SkipString(text, i, i > 0 && text[i - 1] == '$') - 1;
                else if (c == '\'')
                {
                    // A character: 'x' or an escape
                    var end = text.IndexOf('\'', i + (i + 1 < text.Length && text[i + 1] == '\\' ? 3 : 2));
                    if (end < 0 || end - i > 12) continue; // No character after all
                    i = end;
                }
                else if (c == '/' && i + 1 < text.Length && text[i + 1] == '/')
                {
                    i = text.IndexOf('\n', i);
                    if (i < 0) return -1;
                }
                else if (c == '/' && i + 1 < text.Length && text[i + 1] == '*')
                {
                    i = text.IndexOf("*/", i + 2, StringComparison.Ordinal);
                    if (i < 0) return -1;
                    i++;
                }
                else if (c == '{') i = SkipCode(text, i + 1, '}') - 1;
                else if (c == '(') i = SkipCode(text, i + 1, ')') - 1;
                else if (c == '[') i = SkipCode(text, i + 1, ']') - 1;
                if (i < 0) return -1;
            }
            return -1;
        }

        static readonly Regex commandHead = new Regex(@"^(?<attributes>(\[[^\]]*\]\s*)*)command\b");
        static readonly Regex invokeEventHead = new Regex(@"^event\s+[A-Za-z_][A-Za-z0-9_]*_(Invoked|Repeated)$");

        // Lowered Purr but for its code: every declaration of a type whole (a component, a singleton, a struct, an
        // enum, an event, an input, a scene, the settings), a command's attributes, payload and name, and nothing of
        // a system, a handler, a view or a function, whose parameters are what its code reaches and so change with
        // it. Single-pass O(N); empty namespace blocks (holding only functions/systems/handlers) and internal Invoke
        // events are omitted so adding a new method anywhere doesn't trip the gate. Null where the text can't be read.
        internal static string Shape(string text)
        {
            var stack = new Stack<(string head, StringBuilder body)>();
            stack.Push((null, new StringBuilder()));
            var headBuf = new StringBuilder();
            for (var i = 0; i < text.Length; i++)
            {
                var c = text[i];
                if (c == '/' && i + 1 < text.Length && text[i + 1] == '/')
                {
                    var end = text.IndexOf('\n', i);
                    if (end < 0) break;
                    i = end;
                    continue;
                }
                if (c == '/' && i + 1 < text.Length && text[i + 1] == '*')
                {
                    var end = text.IndexOf("*/", i + 2, StringComparison.Ordinal);
                    if (end < 0) return null;
                    i = end + 1;
                    continue;
                }
                if (c == '"')
                {
                    var afterStr = SkipString(text, i, false);
                    if (afterStr < 0) return null;
                    headBuf.Append(text, i, afterStr - i);
                    i = afterStr - 1;
                    continue;
                }
                if (c == '(' || c == '[')
                {
                    var afterGroup = SkipCode(text, i + 1, c == '(' ? ')' : ']');
                    if (afterGroup < 0) return null;
                    headBuf.Append(text, i, afterGroup - i);
                    i = afterGroup - 1;
                    continue;
                }
                if (c == ';')
                {
                    var stmt = headBuf.ToString().Trim();
                    headBuf.Clear();
                    if (stmt.Length > 0) stack.Peek().body.Append(stmt).Append(";\n");
                    continue;
                }
                if (c == '}')
                {
                    if (headBuf.ToString().Trim().Length > 0 || stack.Count <= 1) return null;
                    headBuf.Clear();
                    var closed = stack.Pop();
                    if (closed.body.Length > 0)
                        stack.Peek().body.Append(closed.head).Append(" {\n").Append(closed.body).Append("}\n");
                    continue;
                }
                if (c != '{')
                {
                    headBuf.Append(c);
                    continue;
                }
                var head = headBuf.ToString().Trim();
                headBuf.Clear();
                if (head.StartsWith("namespace", StringComparison.Ordinal))
                {
                    stack.Push((head, new StringBuilder()));
                    continue;
                }
                var after = SkipCode(text, i + 1, '}');
                if (after < 0) return null;
                if (!head.EndsWith(")", StringComparison.Ordinal))
                {
                    if (!invokeEventHead.IsMatch(head))
                        stack.Peek().body.Append(head).Append(' ').Append(text, i, after - i).Append('\n');
                }
                else if (commandHead.IsMatch(head))
                {
                    // command(payload) Name(what its code reaches)
                    var payload = head.IndexOf('(', commandHead.Match(head).Length);
                    var named = payload < 0 ? -1 : SkipCode(head, payload + 1, ')');
                    var reaches = named < 0 ? -1 : head.IndexOf('(', named);
                    if (reaches < 0) return null;
                    stack.Peek().body.Append(head, 0, reaches).Append('\n');
                }
                i = after - 1;
            }
            return stack.Count == 1 && headBuf.ToString().Trim().Length == 0 ? stack.Pop().body.ToString() : null;
        }

        // What of an assembly's lowering is other than the loaded scripts were made with, in words, or null
        static string Differs(Lowered now, Lowered then, string assembly)
        {
            if (now.purr == null) return "its simulated code was removed";
            if (now.told != then.told)
            {
                // Which simulated classes: each one's part of the facts, by its name
                var was = new Dictionary<string, string>(then.parts, StringComparer.Ordinal);
                var named = new List<string>();
                foreach (var part in now.parts)
                {
                    if (!was.TryGetValue(part.Key, out var old)) named.Add(part.Key + " (new)");
                    else if (old != part.Value) named.Add(part.Key);
                    was.Remove(part.Key);
                }
                foreach (var gone in was.Keys) named.Add(gone + " (gone)");
                return named.Count > 0
                    ? "fields, simulated methods or commands changed in " + string.Join(", ", named)
                    : "a type, input action or camera value its simulated classes use changed";
            }
            // A newly added [Simulate] / [On<T>] method is safe to hot reload unless the loaded assembly already has a
            // plain C# method of that exact name (which Unity could still send MonoBehaviour messages to).
            if (now.methods != null && then.methods != null)
            {
                var known = new HashSet<string>(StringComparer.Ordinal);
                foreach (var m in then.methods) known.Add(m.Class + "\n" + m.Method);
                foreach (var m in now.methods)
                {
                    if (known.Contains(m.Class + "\n" + m.Method)) continue;
                    var loadedType = Type.GetType($"{m.Class}, {assembly}");
                    if (loadedType == null) continue;
                    const BindingFlags Own = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;
                    foreach (var existing in loadedType.GetMethods(Own))
                    {
                        if (existing.Name == m.Method)
                            return $"{m.Identity}.{m.Method} is already plain C# in the loaded scripts";
                    }
                }
            }
            if (now.shape == null || now.shape != then.shape) return "a component, singleton, struct, enum, event, input or command it declares changed";
            return null;
        }

        // Exposed for tests of the live hot-reload gate (LiveTests)
        internal static string CheckChange(string nowPurr, string nowFacts, string thenPurr, string thenFacts, string assembly)
        {
            var now = new Lowered
            {
                purr = nowPurr == null ? null : Encoding.UTF8.GetBytes(nowPurr),
                shape = nowPurr == null ? null : Shape(nowPurr),
            };
            now.told = nowFacts == null ? "" : ParseFacts(nowFacts, out now.parts, out now.methods);
            var then = new Lowered
            {
                purr = thenPurr == null ? null : Encoding.UTF8.GetBytes(thenPurr),
                shape = thenPurr == null ? null : Shape(thenPurr),
            };
            then.told = thenFacts == null ? "" : ParseFacts(thenFacts, out then.parts, out then.methods);
            return Differs(now, then, assembly);
        }

        const string WaitsAs = "Prefab and scene changes still apply";

        static void Waits(string assembly, string what, bool putBack)
        {
            if (waits.TryGetValue(assembly, out var said) && said == what) return;
            waits[assembly] = what;
            Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                $"purr: this change to {assembly} waits until Play ends ({what}). The match keeps the old build. " +
                (putBack ? $"{WaitsAs}. Undo the change to keep hot reloading {assembly}'s code."
                         : "The game doesn't build again until then."));
            PurrBuild.Notify($"{assembly}'s change waits until Play ends. See the Console.");
        }

        // A save that leaves the match as it was: what it changed is plain C#, which Unity loads
        static void Later(string why)
        {
            Debug.LogFormat(LogType.Log, LogOption.NoStacktrace, null, "{0}", $"purr: {why}.");
            PurrBuild.Notify("No simulated code changed. Other C# waits until Play ends.");
        }

        /// <summary>
        /// Whether the game may be built for the match that plays: false where the C# Unity itself compiled while
        /// playing changed more than the code of its simulated methods, which the loaded scripts weren't made for.
        /// </summary>
        internal static bool Fits()
        {
            var fits = true;
            foreach (var kept in loaded)
            {
                var what = Differs(Read(LoweredFolder, kept.Key), kept.Value, kept.Key);
                if (what == null) continue;
                Waits(kept.Key, what, false);
                fits = false;
            }
            return fits;
        }

        // Once an editor's frame while the game plays. True while a compile goes on, which the game's build waits for.
        internal static bool Update()
        {
            if (running != null)
            {
                if (running.Over) Finish();
                return running != null;
            }
            if (pending.Count == 0) return false;
            // Unity compiles the scripts itself while playing where it is set to, and its compile lowers them
            if (!PurrBuild.ScriptsCompileAfterPlay)
            {
                pending.Clear();
                return false;
            }
            // The game's build waits for a script that changed to be lowered: a .purr file saved with it goes in the
            // same build, not one before. Unity's AssetPostprocessor already batches imported files; 50 ms catches
            // back-to-back saves without adding noticeable latency.
            if (EditorApplication.timeSinceStartup - pendingAt < 0.05) return true;
            string next = null;
            foreach (var assembly in pending)
            {
                if (next == null || string.CompareOrdinal(assembly, next) < 0) next = assembly;
            }
            pending.Remove(next);
            Start(next);
            return running != null;
        }

        static void Start(string assembly)
        {
            failed = HasErrors;
            HasErrors = false;
            if (structural.TryGetValue(assembly, out var moved))
            {
                Waits(assembly, moved, true);
                return;
            }
            PurrEditorCompile compile;
            try
            {
                compile = PurrEditorCompile.Of(assembly);
            }
            catch (Exception e)
            {
                Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                    $"purr: {assembly}'s C# change waits until Play ends, because {PurrEditorCompile.Records} couldn't be read ({e.Message}).");
                return;
            }
            if (compile == null)
            {
                Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                    $"purr: {assembly}'s C# change waits until Play ends, because {PurrEditorCompile.Records} has no compile step for it.");
                return;
            }
            // A script Unity's compile hasn't listed yet is in none of this: it waits for Unity's own
            if (scripts.TryGetValue(assembly, out var changed))
            {
                var listed = new HashSet<string>(compile.Sources, StringComparer.OrdinalIgnoreCase);
                foreach (var script in changed)
                {
                    if (listed.Contains(script)) continue;
                    structural[assembly] = $"{script} is new";
                    Waits(assembly, structural[assembly], true);
                    return;
                }
            }
            try
            {
                running = new PurrSideCompile(compile, assembly, LimitSeconds);
            }
            catch (Exception e)
            {
                Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                    $"purr: {assembly}'s C# change waits until Play ends, because Unity's compiler couldn't start ({compile.program}: {e.Message}).");
                return;
            }
            compiling = assembly;
            saved.TryGetValue(assembly, out savedNow);
            saved.Remove(assembly);
            task = Progress.Start(TaskName, $"Compiling {assembly} for the running match", Progress.Options.Indefinite);
        }

        static readonly Regex said = new Regex(@"^(?<file>.+?)\((?<line>\d+),(?<column>\d+)\): (?<kind>error|warning) (?<text>.*)$");

        static void Finish()
        {
            var assembly = compiling;
            var folder = running.Folder;
            var texts = new List<string>();
            LastSeconds = running.Seconds;
            var code = running.Finish(texts);
            running = null;
            compiling = null;
            Compiles++;
            if (task >= 0 && Progress.Exists(task))
            {
                Progress.Finish(task);
                Progress.Remove(task);
            }
            task = -1;
            PurrBuild.RemoveLocated(ConsoleIdentifier);
            errors.Clear();
            if (code != 0)
            {
                // The C#'s own errors, or the lowering's: each at its file and line, as Unity's compile says them
                // when Play ends. The lowering writes nothing of an assembly with errors, so the game is as it was.
                HasErrors = true;
                var any = false;
                foreach (var text in texts)
                {
                    var match = said.Match(text);
                    if (match.Success && match.Groups["kind"].Value != "error") continue;
                    if (!match.Success && !text.Contains("error")) continue;
                    any = true;
                    var message = "purr: " + (match.Success ? match.Groups["text"].Value : text);
                    var file = match.Success ? match.Groups["file"].Value.Replace('\\', '/') : "";
                    int.TryParse(match.Groups["line"].Value, out var atLine);
                    int.TryParse(match.Groups["column"].Value, out var atColumn);
                    errors.Add(new PurrMessage { text = message, error = true, file = file, line = atLine, column = atColumn });
                    if (!PurrBuild.LogLocated(message, file, atLine, atColumn, true, ConsoleIdentifier))
                    {
                        Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, AssetDatabase.LoadMainAssetAtPath(file), "{0}",
                            match.Success ? $"{file}({atLine},{atColumn}): {message}" : message);
                    }
                }
                if (!any)
                {
                    Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "{0}",
                        $"purr: Unity's compiler exited with {code} for {assembly}" + (texts.Count > 0 ? ":\n" + string.Join("\n", texts) : " and no output"));
                }
                Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                    $"purr: {assembly}'s C# has errors, so the match keeps the old build. Fix the errors above and save.");
                PurrBuild.Notify($"{assembly} has errors. The match keeps the old build. See the Console.");
                return;
            }
            var now = Read(folder, assembly);
            var what = Differs(now, loaded[assembly], assembly);
            if (what != null)
            {
                Waits(assembly, what, true);
                return;
            }
            // Its simulated classes are as the loaded scripts were made for again: its code goes in as it changes
            var waited = waits.Remove(assembly);
            var has = ReadOrNone(Path.Combine(LoweredFolder, assembly + ".purr"));
            if (savedNow != null && !waited && !failed && has != null && now.purr.SequenceEqual(has))
                Later("no simulated code changed in " + string.Join(", ", savedNow) + ", so the match goes on as it was. Other C# waits until Play ends");
            // The code of its simulated methods alone: the editor's build takes it from here
            PurrLiveHold.Hold();
            var made = Path.Combine(folder, assembly);
            Lowering.Read(made).Write(Path.Combine(LoweredFolder, assembly), Lowering.KeyOf(made));
            PurrBuild.ChangedNow();
        }

        // Play ends: what waits is Unity's to compile and load now
        internal static void End()
        {
            running?.Dispose();
            running = null;
            if (task >= 0 && Progress.Exists(task)) Progress.Remove(task);
            task = -1;
            compiling = null;
            HasErrors = false;
            Release();
            pending.Clear();
            waits.Clear();
            structural.Clear();
            scripts.Clear();
            saved.Clear();
            savedNow = null;
            errors.Clear();
            loaded.Clear();
            PurrBuild.RemoveLocated(ConsoleIdentifier);
        }
    }
}
