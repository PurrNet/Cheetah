// What the lowering wrote of an assembly's simulated classes as Unity compiled it
// (Library/Purr/csharp/<assembly>.identities.json): the post-processor takes from it what
// the compiled assembly doesn't say, which is each class's component and fields under their Purr names, the
// components a class needs on its entity, and each command's name. Read with a reader of its own: the post-processor
// runs in Unity's own process for it, on whichever .NET that editor has, with nothing but Mono.Cecil beside it.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityFacts
    {
        public sealed class Field
        {
            public string Name; // In the component
            public string Key;  // The C# field's own name: <Name>k__BackingField for a property
            public string Kind; // "state", "local", "unity", or "prefab": a prefab the simulation makes entities from,
                                // which stays Unity's own field to plain C# (the prefab the Inspector set)
            // Of a local one, whether the simulation's code reads or writes it: "none", "read", "write" or "both".
            // The lowering says it of the class's own assembly's C# (Said), and purr's last build of what the rest
            // of the game's code does with it, its `.purr` files among it (Use)
            public string Lowered;
            public string Said; // ...as the lowering alone said it
            // Of one typed by an interface the code reaches entities through (IHittable mark), or a list of one, which
            // Unity doesn't save: the field the class is given that Unity saves the object in (<mark>k__BackingField),
            // which the bake reads. Null for every other field.
            public string Saved;
            // Of a string the code reads as a tag, kept by the match as which of the game's tags it holds (a number):
            // no text the running game can hand plain C#
            public bool Tag;
            // Of a "unity" one the class keeps its object's own body, wheel, controller or animator in
            // (`rb = GetComponent<PurrRigidbody>();`): a line only the simulation may run, so plain C# that reads the
            // field is handed the object's
            public bool Own;
        }

        public sealed class Command
        {
            public string Purr;   // The command's name in the schema
            public string Method; // The C# method's
            public int Payload;   // How many values a call sends
        }

        // One of a class's shown lines: what the lowering took out of the
        // simulation, and the member of the class's generated part that runs it as plain C#
        public sealed class ShownLine
        {
            public bool Once;     // Shown once, for an event of the match; else kept true from the class's fields
            public string Method; // The C# method the line is written in
            public int Line;      // ...and its line in the class's file
            public string Plays;  // The generated method: Purr__Once<n>, Purr__Kept<n>
            public int Id;        // Shown once: the number the game's event carries for it
            public int Values;    // ...and how many values it is handed
            public readonly List<string> Follows = new List<string>(); // Kept true: the fields it follows
        }

        public sealed partial class Identity
        {
            public string Name;  // The component's name in the schema
            public string Class; // The C# class, as metadata names it (Outer+Inner for a class inside another)
            public string Assembly; // The assembly it is compiled in, whose file says it
            public readonly List<Field> Fields = new List<Field>();
            public readonly List<string> Requires = new List<string>(); // Components, by their names in the schema
            public readonly List<Command> Commands = new List<Command>();
            public readonly List<ShownLine> Shown = new List<ShownLine>(); // None for a class with no shown line
        }

        // By C# class, and each class of every assembly read by its component's name (a class needs components of
        // other assemblies too)
        public readonly Dictionary<string, Identity> ByClass = new Dictionary<string, Identity>();
        public readonly Dictionary<string, string> ClassOfComponent = new Dictionary<string, string>();
        // The classes of the other assemblies read, with their fields alone: what this assembly's plain code writes
        // of another's [Local] field is sent to the simulation where that one's lowered code reads it
        public readonly Dictionary<string, Identity> Elsewhere = new Dictionary<string, Identity>();
        // The interfaces of the game's that its code reaches simulated classes through (an IDamageable), by the
        // lowering's name (its namespace's and its own), of every assembly read: a field of one is a reference to an
        // entity, and plain C#'s GetComponent of one is answered for the entity, as for a class
        public readonly HashSet<string> Interfaces = new HashSet<string>(StringComparer.Ordinal);

        // What the lowering says of how lowered code uses the [Local] field `key` of the class `metadata`, this
        // assembly's or another's: null where nothing says
        public string Lowered(string metadata, string key)
        {
            if (!ByClass.TryGetValue(metadata, out var identity) && !Elsewhere.TryGetValue(metadata, out identity)) return null;
            foreach (var field in identity.Fields)
            {
                if (field.Key == key) return field.Kind == "local" ? field.Lowered : null;
            }
            return null;
        }

        // The facts of the assembly `assembly`, from the folder the lowering writes in, with the names of every other
        // assembly's classes there. Null where the assembly has no file: compiled with no analyzer, or never yet.
        // `kept` has the folder of each assembly's file that is another than what is there (KeptLowerings).
        public static IdentityFacts Read(string folder, string assembly, IReadOnlyDictionary<string, string> kept = null)
        {
            var own = Path.Combine(kept != null && kept.TryGetValue(assembly, out var its) ? its : folder, assembly + FactsEnd);
            if (!File.Exists(own)) return null;
            var facts = new IdentityFacts();
            facts.Add(File.ReadAllText(own), true, assembly);
            facts.AddOthers(folder, assembly, kept);
            facts.UseBuilds(folder);
            return facts;
        }

        // What the other assemblies' files say, for an assembly with no file of its own (plain scripts alone, whose
        // code may write another assembly's [Local] fields): never null, and empty where there is no folder
        public static IdentityFacts Others(string folder, string assembly, IReadOnlyDictionary<string, string> kept = null)
        {
            var facts = new IdentityFacts();
            facts.AddOthers(folder, assembly, kept);
            facts.UseBuilds(folder);
            return facts;
        }

        // What purr's last build of the editor's game says its code does with each local field, file by file
        // (build.c, write_unity_local_uses; purrc's print_local_uses): beside the folder the lowering writes in
        public const string UsesFile = "local-uses.json";

        // The Purr an assembly's C# was lowered to, as purr names it to the compiler and so in that file
        public static string LoweredFile(string assembly) => "Library/Purr/csharp/" + assembly + ".purr";

        public static string UsesPath(string folder) => Path.Combine(Beside(folder), UsesFile);

        // What an assembly was woven by, of each [Local] field (Record): the editor holds it to what the next build
        // says (PurrLocalUses, in the editor's assembly). Beside the build, and not in the lowering's folder, whose
        // every file is part of what a build is made of
        public static string RecordPath(string folder, string assembly) => Path.Combine(Beside(folder), "woven", assembly + ".uses");

        static string Beside(string folder) => Path.GetDirectoryName(Path.GetFullPath(folder).TrimEnd('/', '\\')) ?? folder;

        void UseBuilds(string folder)
        {
            try
            {
                var path = UsesPath(folder);
                if (File.Exists(path)) Use(File.ReadAllText(path));
            }
            catch (Exception e) when (e is IOException || e is FormatException || e is UnauthorizedAccessException)
            {
                // Being written by a build as this is read, or no file of this purr's: the fields are as the
                // lowering said, and the editor has the scripts compiled again where the build's file says more
            }
        }

        // What the rest of the game's code does with the [Local] fields, added to what the lowering said of each:
        // `json` is local-uses.json. A field a `.purr` file's code reads, or another assembly's lowered C#, is read
        // by the simulation whatever the class's own C# does, and so with a write. The class's own assembly's
        // lowered file is not counted: the lowering said what that code does, in a compile later than the build
        // that wrote the file, so the file may still name a use that C# no longer has. Throws for a file that is
        // no such JSON, having changed nothing.
        public void Use(string json)
        {
            if (!(new Json(json).Value() is Dictionary<string, object> file)) throw new FormatException("local-uses.json isn't a JSON object");
            var uses = new Dictionary<string, Dictionary<string, object>>(StringComparer.Ordinal);
            foreach (var entry in List(file, "localFields"))
            {
                if (!(entry is Dictionary<string, object> use)) continue;
                string of = Text(use, "of"), field = Text(use, "field");
                if (of != null && field != null) uses[of + "\n" + field] = use;
            }
            foreach (var identity in ByClass.Values) Use(identity, uses);
            foreach (var identity in Elsewhere.Values) Use(identity, uses);
        }

        static void Use(Identity identity, Dictionary<string, Dictionary<string, object>> uses)
        {
            var own = LoweredFile(identity.Assembly ?? "");
            foreach (var field in identity.Fields)
            {
                // (with nothing said by the lowering the field is taken as both already)
                if (field.Kind != "local" || field.Said == null || field.Name == null) continue;
                uses.TryGetValue(identity.Name + "\n" + field.Name, out var use);
                field.Lowered = Used(field.Said, use != null && AnyOther(List(use, "reads"), own), use != null && AnyOther(List(use, "writes"), own));
            }
        }

        // `said` with a read and a write more
        public static string Used(string said, bool read, bool write)
        {
            read |= said == "read" || said == "both";
            write |= said == "write" || said == "both";
            return read ? write ? "both" : "read" : write ? "write" : "none";
        }

        // Whether one of `files` is another than `own`
        static bool AnyOther(List<object> files, string own)
        {
            foreach (var file in files)
            {
                if (file is string path && !string.Equals(path.Replace('\\', '/'), own, StringComparison.OrdinalIgnoreCase)) return true;
            }
            return false;
        }

        // What a weave by these facts went by, of each [Local] field the lowering said something of: the field's
        // component, its name, its class's assembly, what the lowering said and what it was taken as, tab between
        // them, a line each in order. The editor says from it whether a later build's local-uses.json makes any
        // of them another (PurrLocalUses).
        public List<string> Record()
        {
            var lines = new List<string>();
            foreach (var identities in new[] { ByClass.Values, Elsewhere.Values })
            {
                foreach (var identity in identities)
                {
                    foreach (var field in identity.Fields)
                    {
                        if (field.Kind == "local" && field.Said != null && field.Name != null)
                            lines.Add(string.Join("\t", identity.Name, field.Name, identity.Assembly ?? "", field.Said, field.Lowered));
                    }
                }
            }
            lines.Sort(StringComparer.Ordinal);
            return lines;
        }

        const string FactsEnd = ".identities.json";

        void AddOthers(string folder, string assembly, IReadOnlyDictionary<string, string> kept)
        {
            var others = new SortedDictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var other in Directory.Exists(folder) ? Directory.GetFiles(folder, "*" + FactsEnd) : Array.Empty<string>())
            {
                var name = Path.GetFileName(other);
                others[name.Substring(0, name.Length - FactsEnd.Length)] = other;
            }
            if (kept != null)
            {
                foreach (var its in kept) others[its.Key] = Path.Combine(its.Value, its.Key + FactsEnd);
            }
            others.Remove(assembly);
            foreach (var other in others)
            {
                if (!File.Exists(other.Value)) continue; // Kept, with no simulated class
                try
                {
                    Add(File.ReadAllText(other.Value), false, other.Key);
                }
                catch (Exception e) when (e is IOException || e is FormatException)
                {
                    // Another assembly's, being written as this one is read (Unity compiles them at once): a class
                    // that needs one of its components is told so by the post-processor
                }
            }
        }

        public static IdentityFacts Parse(string json)
        {
            var facts = new IdentityFacts();
            facts.Add(json, true, null);
            return facts;
        }

        // `assembly` is the file's, by its name: the file's own word for it comes first
        void Add(string json, bool own, string assembly)
        {
            if (!(new Json(json).Value() is Dictionary<string, object> file)) throw new FormatException("the identities file isn't a JSON object");
            assembly = Text(file, "assembly") ?? assembly;
            foreach (var entry in List(file, "identities"))
            {
                if (!(entry is Dictionary<string, object> said)) continue;
                var identity = new Identity { Name = Text(said, "name"), Class = Text(said, "class"), Assembly = assembly };
                if (identity.Name == null || identity.Class == null) continue;
                ClassOfComponent[identity.Name] = identity.Class;
                foreach (var face in List(said, "interfaces"))
                {
                    if (face is string name) Interfaces.Add(name);
                }
                foreach (var f in List(said, "fields"))
                {
                    if (!(f is Dictionary<string, object> field)) continue;
                    var lowered = Text(field, "lowered");
                    identity.Fields.Add(new Field { Name = Text(field, "name"), Key = Text(field, "key"), Kind = Text(field, "kind"), Lowered = lowered, Said = lowered, Saved = Text(field, "saved"), Tag = Yes(field, "tag"), Own = Yes(field, "own") });
                }
                AddStatics(identity, said); // (IdentityFacts.Statics.cs)
                if (!own)
                {
                    Elsewhere[identity.Class] = identity;
                    continue;
                }
                foreach (var needed in List(said, "requires"))
                {
                    if (needed is string name) identity.Requires.Add(name);
                }
                foreach (var c in List(said, "commands"))
                {
                    if (c is Dictionary<string, object> command)
                        identity.Commands.Add(new Command { Purr = Text(command, "purr"), Method = Text(command, "method"), Payload = List(command, "payload").Count });
                }
                foreach (var s in List(said, "shown"))
                {
                    if (!(s is Dictionary<string, object> shown)) continue;
                    var timing = Text(shown, "timing");
                    var line = new ShownLine { Once = timing == "once", Method = Text(shown, "method"), Line = Whole(shown, "line"), Plays = Text(shown, "plays"), Id = Whole(shown, "id"), Values = List(shown, "values").Count };
                    if (line.Plays == null || (timing != "once" && timing != "kept"))
                        throw new FormatException($"the identities file has a View or raise of `{identity.Class}` with no `plays`, or with unknown timing `{timing}`");
                    foreach (var followed in List(shown, "follows"))
                    {
                        if (followed is string name) line.Follows.Add(name);
                    }
                    identity.Shown.Add(line);
                }
                AddViews(identity, said); // (IdentityFacts.Views.cs)
                ByClass[identity.Class] = identity;
            }
            if (own)
                AddStaticViews(file); // (IdentityFacts.Views.cs)
        }

        static bool Yes(Dictionary<string, object> from, string key) => from.TryGetValue(key, out var value) && value is bool yes && yes;

        static string Text(Dictionary<string, object> from, string key) => from.TryGetValue(key, out var value) ? value as string : null;

        static int Whole(Dictionary<string, object> from, string key) => from.TryGetValue(key, out var value) && value is double number ? (int)number : 0;

        static List<object> List(Dictionary<string, object> from, string key) =>
            from.TryGetValue(key, out var value) && value is List<object> list ? list : new List<object>();

        // JSON as the lowering writes it: objects, arrays, strings, numbers, true, false and null
        sealed class Json
        {
            readonly string text;
            int at;

            public Json(string text)
            {
                this.text = text;
            }

            public object Value()
            {
                Blank();
                if (at >= text.Length) throw new FormatException("the identities file ends in the middle of a value");
                var c = text[at];
                if (c == '{') return Object();
                if (c == '[') return Array();
                if (c == '"') return String();
                if (Word("true")) return true;
                if (Word("false")) return false;
                if (Word("null")) return null;
                var start = at;
                while (at < text.Length && (char.IsDigit(text[at]) || text[at] == '-' || text[at] == '+' || text[at] == '.' || text[at] == 'e' || text[at] == 'E')) at++;
                if (at == start) throw new FormatException($"the identities file has `{c}` where a value starts, at character {at}");
                return double.Parse(text.Substring(start, at - start), CultureInfo.InvariantCulture);
            }

            bool Word(string word)
            {
                if (string.CompareOrdinal(text, at, word, 0, word.Length) != 0) return false;
                at += word.Length;
                return true;
            }

            void Blank()
            {
                while (at < text.Length && char.IsWhiteSpace(text[at])) at++;
            }

            void Take(char c)
            {
                Blank();
                if (at >= text.Length || text[at] != c) throw new FormatException($"the identities file has no `{c}` at character {at}");
                at++;
            }

            bool Next(char close)
            {
                Blank();
                if (at < text.Length && text[at] == close)
                {
                    at++;
                    return false;
                }
                return true;
            }

            Dictionary<string, object> Object()
            {
                var made = new Dictionary<string, object>();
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
                    if (at >= text.Length) throw new FormatException("the identities file ends in the middle of a string");
                    var c = text[at++];
                    if (c == '"') return made.ToString();
                    if (c != '\\')
                    {
                        made.Append(c);
                        continue;
                    }
                    if (at >= text.Length) throw new FormatException("the identities file ends in the middle of a string");
                    c = text[at++];
                    switch (c)
                    {
                    case 'n': made.Append('\n'); break;
                    case 't': made.Append('\t'); break;
                    case 'r': made.Append('\r'); break;
                    case 'b': made.Append('\b'); break;
                    case 'f': made.Append('\f'); break;
                    case 'u':
                        if (at + 4 > text.Length) throw new FormatException("the identities file ends in the middle of a string");
                        made.Append((char)int.Parse(text.Substring(at, 4), NumberStyles.HexNumber, CultureInfo.InvariantCulture));
                        at += 4;
                        break;
                    default: made.Append(c); break;
                    }
                }
            }
        }
    }
}
