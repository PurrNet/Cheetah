// The plain half of shown lines (Lowerer.Identity.Shown.cs): for each file
// of the game's with shown lines, a file of parts of its classes, written into the compilation. A class's part has
//
//  - a method for each run of lines shown once, `Purr__Once<n>`, which takes the values the run is handed and holds
//    the lines as they were written, under `#line` so a breakpoint, a step and an exception land in the game's file;
//  - a method for each line kept true, `Purr__Kept<n>`, the line as it was written;
//  - IShownOnce.PurrPlay, which Unity's runner calls with a made event's line and values: it runs that line's method;
//  - a method for each [ViewCall] of the class's own (Lowerer.Identity.ViewCall.cs), `Purr__Once<n>` too, which calls
//    it with the values the call carried; and for the class's static ones `Purr__Called`, which the host calls with a
//    made event that names no entity and which calls the method whose number the event has;
//  - IShownKept.PurrShow, which the runner calls after a frame's fields are filled and when the object first shows
//    its entity: it runs the kept lines whose fields changed since it last looked, and keeps what it saw;
//  - IShownKept.PurrChanged, which the runner calls once a frame for the class: it finds the next instance one of
//    whose fields changed, by the same comparisons, so a frame that changed nothing calls nothing for any instance.
//
// The parts are C# 9, as Unity compiles it, and name everything of their own in full (`global::`): the lines they
// hold are read under the usings of the file they came from, which the part repeats.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Generator
    {
        // The files written, compared by their text: a compile that changes none of them writes nothing again.
        sealed class ShownFiles : IEquatable<ShownFiles>
        {
            public static readonly ShownFiles None = new ShownFiles(new List<KeyValuePair<string, string>>());

            public readonly List<KeyValuePair<string, string>> Files;

            public ShownFiles(List<KeyValuePair<string, string>> files)
            {
                Files = files;
            }

            public bool Equals(ShownFiles other) =>
                other != null && Files.Count == other.Files.Count && Files.Zip(other.Files, (a, b) => a.Key == b.Key && a.Value == b.Value).All(same => same);

            public override bool Equals(object other) => Equals(other as ShownFiles);

            public override int GetHashCode() => Files.Aggregate(Files.Count, (hash, file) => unchecked(hash * 31 + file.Key.GetHashCode()));
        }

        static ShownFiles Shown(Compilation compilation, CancellationToken cancel)
        {
            // A part needs a class that is `partial` and derives from something: with none, nothing is studied
            if (!GameCode.MayHold(compilation) || !GameCode.Has(compilation, cancel) || !compilation.SyntaxTrees.Any(tree => MayHaveParts(tree, cancel)))
                return ShownFiles.None;
            IReadOnlyList<ShownPart> parts;
            try
            {
                parts = Lowerer.ShownParts(compilation, cancel);
            }
            catch (OperationCanceledException)
            {
                throw;
            }
            catch (Exception)
            {
                // The lowering runs the same study, and says what went wrong where it can be read (PCS0999)
                return ShownFiles.None;
            }
            return parts.Count == 0 ? ShownFiles.None : new ShownFiles(ShownSources(parts));
        }

        static bool MayHaveParts(SyntaxTree tree, CancellationToken cancel) =>
            tree.GetRoot(cancel).DescendantNodes(n => n is CompilationUnitSyntax || n is BaseNamespaceDeclarationSyntax || n is TypeDeclarationSyntax)
                .OfType<ClassDeclarationSyntax>().Any(c => c.Modifiers.Any(SyntaxKind.PartialKeyword)
                    // (a class with no base may still hold a static [ViewCall], which takes a part: by its marks alone)
                    && (c.BaseList != null || c.Members.Any(m => m is MethodDeclarationSyntax method && method.AttributeLists.Count > 0 && method.Modifiers.Any(SyntaxKind.StaticKeyword))));

        /// <summary>
        /// The generated parts of a compilation's classes with shown lines, each with the name it is written under:
        /// what the generator adds, for a caller that compiles a game's C# without running generators.
        /// </summary>
        public static IReadOnlyList<KeyValuePair<string, string>> ShownSources(Compilation compilation, CancellationToken cancel = default) =>
            Shown(compilation, cancel).Files;

        // What a class's declaration in one file gets: its lines' methods, and (in one of its files) what the runner calls
        sealed class Members
        {
            public readonly List<string> Methods = new List<string>();
            public ShownPart Runner;
        }

        static List<KeyValuePair<string, string>> ShownSources(IReadOnlyList<ShownPart> parts)
        {
            var byTree = new Dictionary<SyntaxTree, Dictionary<TypeDeclarationSyntax, Members>>();
            Members of(SyntaxNode method) => ofType((TypeDeclarationSyntax)method.Parent);
            Members ofType(TypeDeclarationSyntax type)
            {
                if (!byTree.TryGetValue(type.SyntaxTree, out var types))
                    byTree[type.SyntaxTree] = types = new Dictionary<TypeDeclarationSyntax, Members>();
                if (!types.TryGetValue(type, out var members))
                    types[type] = members = new Members();
                return members;
            }
            foreach (var part in parts)
            {
                Members first = null;
                foreach (var run in part.Once)
                {
                    var members = of(run.Syntax);
                    first = first ?? members;
                    members.Methods.Add(OnceMethod(run));
                }
                foreach (var line in part.Kept)
                {
                    var members = of(line.Run.Syntax);
                    first = first ?? members;
                    members.Methods.Add(KeptMethod(line));
                }
                // The class's static [ViewCall]s have no method of their own: `Purr__Called` calls each
                foreach (var run in part.Called)
                    first = first ?? of(run.Syntax);
                // A class with no lines of its own whose UnityEvents another raises: its first declaration takes the part
                if (first == null && part.Quiet.Count > 0)
                {
                    var declared = part.Class.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<TypeDeclarationSyntax>().Where(t => !(t.SyntaxTree.FilePath ?? "").EndsWith(Lowerer.ShownFileEnd, StringComparison.Ordinal))
                        .OrderBy(t => t.SyntaxTree.FilePath, StringComparer.Ordinal).ThenBy(t => t.SpanStart).FirstOrDefault();
                    if (declared != null)
                        first = ofType(declared);
                }
                if (first != null)
                    first.Runner = part;
            }

            var files = new List<KeyValuePair<string, string>>();
            var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var tree in byTree.Keys.OrderBy(t => t.FilePath, StringComparer.Ordinal))
            {
                var types = byTree[tree];
                var holding = new HashSet<SyntaxNode>(types.Keys.SelectMany(t => t.AncestorsAndSelf()));
                var text = new StringBuilder();
                string file = string.IsNullOrEmpty(tree.FilePath) ? "Game" : System.IO.Path.GetFileNameWithoutExtension(tree.FilePath);
                text.Append("// <auto-generated/>\n");
                text.Append("// Generated by PurrNet.Cheetah from ").Append(file).Append(".cs: the code each machine runs for itself, like Views and\n// C# event raises. Don't edit.\n");
                text.Append("#pragma warning disable\n");
                var root = (CompilationUnitSyntax)tree.GetRoot();
                foreach (var alias in root.Externs)
                    text.Append(alias.ToString()).Append('\n');
                foreach (var use in root.Usings.Where(u => u.GlobalKeyword.IsKind(SyntaxKind.None)))
                    text.Append(use.ToString()).Append('\n');
                Write(text, root.Members, types, holding, 0);
                string name = file;
                for (int n = 2; !names.Add(name); n++)
                    name = file + "_" + n.ToString(CultureInfo.InvariantCulture);
                files.Add(new KeyValuePair<string, string>(name + Lowerer.ShownFileEnd, text.ToString().Replace("\r\n", "\n")));
            }
            return files;
        }

        static void Write(StringBuilder text, SyntaxList<MemberDeclarationSyntax> members, Dictionary<TypeDeclarationSyntax, Members> types, HashSet<SyntaxNode> holding, int depth)
        {
            string indent = new string(' ', depth * 4);
            foreach (var member in members.Where(holding.Contains))
            {
                text.Append('\n');
                switch (member)
                {
                    case BaseNamespaceDeclarationSyntax space:
                        text.Append(indent).Append("namespace ").Append(space.Name.ToString()).Append('\n').Append(indent).Append("{\n");
                        foreach (var alias in space.Externs)
                            text.Append(indent).Append("    ").Append(alias.ToString()).Append('\n');
                        foreach (var use in space.Usings)
                            text.Append(indent).Append("    ").Append(use.ToString()).Append('\n');
                        Write(text, space.Members, types, holding, depth + 1);
                        text.Append(indent).Append("}\n");
                        break;
                    case TypeDeclarationSyntax type:
                        types.TryGetValue(type, out var own);
                        text.Append(indent).Append("partial ").Append(type.Keyword.Text).Append(' ').Append(type.Identifier.Text).Append(type.TypeParameterList?.ToString() ?? "");
                        if (own?.Runner != null)
                        {
                            var runs = new List<string>();
                            if (own.Runner.Once.Count > 0)
                                runs.Add("global::PurrNet.Cheetah.IShownOnce");
                            if (own.Runner.Kept.Count > 0)
                                runs.Add("global::PurrNet.Cheetah.IShownKept");
                            if (own.Runner.Quiet.Count > 0)
                                runs.Add("global::PurrNet.Cheetah.IShownWired");
                            if (runs.Count > 0)
                                text.Append(" : ").Append(string.Join(", ", runs));
                        }
                        text.Append('\n').Append(indent).Append("{\n");
                        bool first = true;
                        if (own != null)
                        {
                            foreach (var method in own.Methods)
                            {
                                if (!first)
                                    text.Append('\n');
                                first = false;
                                Indented(text, method, depth + 1);
                            }
                            if (own.Runner != null)
                            {
                                if (!first)
                                    text.Append('\n');
                                first = false;
                                Indented(text, Runner(own.Runner, type.Identifier.Text + (type.TypeParameterList?.ToString() ?? "")), depth + 1);
                            }
                        }
                        Write(text, type.Members, types, holding, depth + 1);
                        text.Append(indent).Append("}\n");
                        break;
                }
            }
        }

        // Generated lines take the depth they are written at; a `#line` and the game's own lines after it stand as
        // they are (a directive starts its line, and a game's line keeps the column it had in its file)
        static void Indented(StringBuilder text, string member, int depth)
        {
            string indent = new string(' ', depth * 4);
            bool game = false;
            foreach (var line in member.TrimEnd('\n').Split('\n'))
            {
                if (line.Length == 0)
                {
                    text.Append('\n');
                    continue;
                }
                if (line.StartsWith("#line", StringComparison.Ordinal))
                {
                    game = !line.StartsWith("#line default", StringComparison.Ordinal) && !line.StartsWith("#line hidden", StringComparison.Ordinal);
                    text.Append(line).Append('\n');
                    continue;
                }
                text.Append(game ? "" : indent).Append(line).Append('\n');
            }
        }

        // A line's method is no part of what the game's author calls, and is never folded into its caller: an
        // exception a line throws is reported at the line, in the game's file, in a build that optimizes too
        const string Hidden = "[global::System.ComponentModel.EditorBrowsable(global::System.ComponentModel.EditorBrowsableState.Never)]\n"
            + "[global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]";

        static string TypeOf(ITypeSymbol type) => type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);

        // A line of the game's as the part holds it: at its own line and column of its own file, with each value it is
        // handed named by its parameter.
        static void Line(StringBuilder text, SyntaxNode node, IEnumerable<ShownValue> handed)
        {
            var tree = node.SyntaxTree;
            var source = tree.GetText();
            var span = node.Span;
            var replaced = new List<KeyValuePair<Microsoft.CodeAnalysis.Text.TextSpan, string>>();
            if (handed != null)
                foreach (var value in handed)
                    foreach (var at in value.At.Where(a => span.Contains(a.Span)))
                        replaced.Add(new KeyValuePair<Microsoft.CodeAnalysis.Text.TextSpan, string>(at.Span, value.Name));
            replaced.Sort((a, b) => a.Key.Start.CompareTo(b.Key.Start));
            var written = new StringBuilder();
            int from = span.Start;
            foreach (var replace in replaced)
            {
                if (replace.Key.Start < from)
                    continue;
                written.Append(source.ToString(Microsoft.CodeAnalysis.Text.TextSpan.FromBounds(from, replace.Key.Start))).Append(replace.Value);
                from = replace.Key.End;
            }
            written.Append(source.ToString(Microsoft.CodeAnalysis.Text.TextSpan.FromBounds(from, span.End)));
            if (!(node is StatementSyntax))
                written.Append(';');
            var start = tree.GetLineSpan(span).StartLinePosition;
            // A path C# can't write in a directive leaves the line where the part has it
            bool mapped = !string.IsNullOrEmpty(tree.FilePath) && tree.FilePath.IndexOfAny(new[] { '"', '\n', '\r' }) < 0;
            if (mapped)
                text.Append("#line ").Append((start.Line + 1).ToString(CultureInfo.InvariantCulture)).Append(" \"").Append(tree.FilePath).Append("\"\n");
            else
                text.Append("#line default\n");
            text.Append(new string(' ', start.Character)).Append(written.ToString().Replace("\r\n", "\n")).Append('\n');
        }

        static string OnceMethod(ShownRun run)
        {
            var text = new StringBuilder();
            text.Append(Hidden).Append('\n');
            if (Lowerer.IsDev(run.Method))
                text.Append(DevMark).Append('\n'); // Its lines are no release's either
            text.Append("void ").Append(run.Name).Append('(').Append(string.Join(", ", run.Handed.Select(v => TypeOf(v.Type) + " " + v.Name))).Append(")\n{\n");
            // A [ViewCall]'s: the method itself, on this object, with what the call carried (an override runs in its place)
            if (run.Called != null)
            {
                text.Append("    this.").Append(Escape(run.Method.Name)).Append('(').Append(string.Join(", ", run.Handed.Select(v => v.Name))).Append(");\n}\n");
                return text.ToString();
            }
            // (A View's lines are its lambda's: a `return` in it leaves the method as it left the lambda)
            foreach (var line in run.Once)
                foreach (var node in line.Body ?? new List<SyntaxNode> { line.Node })
                    Line(text, node, run.Handed);
            text.Append("#line default\n}\n");
            return text.ToString();
        }

        static string KeptMethod(ShownLine line)
        {
            var text = new StringBuilder();
            text.Append(Hidden).Append('\n');
            if (Lowerer.IsDev(line.Run.Method))
                text.Append(DevMark).Append('\n');
            text.Append("void ").Append(line.Name).Append("()\n{\n");
            Line(text, line.Node, null);
            text.Append("#line default\n}\n");
            return text.ToString();
        }

        // The parts of the vectors, rotations and colors a field can be: the real ones, and the whole ones
        static readonly Dictionary<string, string[]> Reals = new Dictionary<string, string[]>(StringComparer.Ordinal)
        {
            ["UnityEngine.Vector2"] = new[] { "x", "y" }, ["UnityEngine.Vector3"] = new[] { "x", "y", "z" }, ["UnityEngine.Vector4"] = new[] { "x", "y", "z", "w" },
            ["UnityEngine.Quaternion"] = new[] { "x", "y", "z", "w" }, ["UnityEngine.Color"] = new[] { "r", "g", "b", "a" },
            ["Unity.Mathematics.float2"] = new[] { "x", "y" }, ["Unity.Mathematics.float3"] = new[] { "x", "y", "z" }, ["Unity.Mathematics.float4"] = new[] { "x", "y", "z", "w" },
            ["Unity.Mathematics.quaternion"] = new[] { "value.x", "value.y", "value.z", "value.w" },
            ["Godot.Vector2"] = new[] { "X", "Y" }, ["Godot.Vector3"] = new[] { "X", "Y", "Z" }, ["Godot.Vector4"] = new[] { "X", "Y", "Z", "W" },
            ["Godot.Quaternion"] = new[] { "X", "Y", "Z", "W" }, ["Godot.Color"] = new[] { "R", "G", "B", "A" },
        };
        static readonly Dictionary<string, string[]> Wholes = new Dictionary<string, string[]>(StringComparer.Ordinal)
        {
            ["UnityEngine.Vector2Int"] = new[] { "x", "y" }, ["UnityEngine.Vector3Int"] = new[] { "x", "y", "z" },
            ["Unity.Mathematics.int2"] = new[] { "x", "y" }, ["Unity.Mathematics.int3"] = new[] { "x", "y", "z" },
            ["Godot.Vector2I"] = new[] { "X", "Y" }, ["Godot.Vector3I"] = new[] { "X", "Y", "Z" },
        };

        // Whether two values of a type differ, exactly: a real number as `Equals` has it (NaN is itself, where `!=`
        // would say a NaN changes every frame), a vector part by part (Unity's `!=` on one takes near for same, and
        // its `Equals` is Unity's to change)
        static string Differs(ITypeSymbol type, string a, string b)
        {
            switch (type.SpecialType)
            {
                case SpecialType.System_Boolean:
                case SpecialType.System_Byte:
                case SpecialType.System_Int32:
                case SpecialType.System_Int64:
                    return a + " != " + b;
                case SpecialType.System_String:
                    return "!global::System.String.Equals(" + a + ", " + b + ")";
            }
            if (type.TypeKind == TypeKind.Enum)
                return a + " != " + b;
            string name = type.ToDisplayString();
            if (Reals.TryGetValue(name, out var reals))
                return "(" + string.Join(" | ", reals.Select(part => "!" + a + "." + part + ".Equals(" + b + "." + part + ")")) + ")";
            if (Wholes.TryGetValue(name, out var wholes))
                return "(" + string.Join(" | ", wholes.Select(part => a + "." + part + " != " + b + "." + part)) + ")";
            return "!" + a + ".Equals(" + b + ")";
        }

        // The constant that holds the number of the run `Purr__Once<n>` plays: `Purr__Line<n>`
        static string LineConstant(string plays) => "Purr__Line" + plays.Substring("Purr__Once".Length);

        // `type` is the class as its own body names it
        static string Runner(ShownPart part, string type)
        {
            var text = new StringBuilder();
            if (part.Once.Count > 0)
            {
                // Each run's number, as the game's made event carries it: a constant of the class, which Unity's
                // post-processor reads from the compiled assembly and holds against the record the lowering wrote
                // (IdentityWeaver, "the two halves"), and which the switch below is written from
                foreach (var run in part.Once)
                    text.Append("const int ").Append(LineConstant(run.Name)).Append(" = ").Append(run.Id.ToString(CultureInfo.InvariantCulture)).Append(";\n");
                text.Append('\n');
                // The lines are played by a method of the class's own, which a class under this one calls for a line
                // it hasn't: an explicit implementation can't be reached from there, and a class that implements the
                // interface again (one with lines of its own) would otherwise hide every line of the classes above it
                text.Append("[global::System.ComponentModel.EditorBrowsable(global::System.ComponentModel.EditorBrowsableState.Never)]\n");
                text.Append("protected ").Append(part.OnceAbove ? "new " : "").Append("bool Purr__Play(int line, ref global::PurrNet.Cheetah.ShownValues values)\n{\n");
                text.Append("    switch (line)\n    {\n");
                foreach (var run in part.Once)
                {
                    text.Append("        case ").Append(LineConstant(run.Name)).Append(":\n            this.").Append(run.Name).Append('(')
                        .Append(string.Join(", ", run.Handed.Select((v, i) => v.Cast + "values." + v.Reader + "(" + i.ToString(CultureInfo.InvariantCulture) + ")"))).Append(");\n            return true;\n");
                }
                text.Append("        default:\n            return ").Append(part.OnceAbove ? "base.Purr__Play(line, ref values)" : "false").Append(";\n    }\n}\n\n");
                text.Append("bool global::PurrNet.Cheetah.IShownOnce.PurrPlay(int line, ref global::PurrNet.Cheetah.ShownValues values) => this.Purr__Play(line, ref values);\n");
            }
            if (part.Kept.Count > 0)
            {
                if (part.Once.Count > 0)
                    text.Append('\n');
                foreach (var watched in part.Watched)
                    text.Append("[global::System.NonSerialized] ").Append(TypeOf(watched.Type)).Append(" Purr__kept_").Append(watched.Field.Name).Append(";\n");
                text.Append('\n');
                // The lines are run by a method of the class's own, as the lines shown once are played: a class under
                // this one with lines kept true of its own runs this one's first (`base.Purr__Show`)
                text.Append("[global::System.ComponentModel.EditorBrowsable(global::System.ComponentModel.EditorBrowsableState.Never)]\n");
                text.Append("protected ").Append(part.KeptAbove ? "new " : "").Append("void Purr__Show(bool first)\n{\n");
                if (part.KeptAbove)
                    text.Append("    base.Purr__Show(first);\n");
                for (int i = 0; i < part.Watched.Count; i++)
                {
                    string field = part.Watched[i].Field.Name;
                    text.Append("    bool changed").Append(i.ToString(CultureInfo.InvariantCulture)).Append(" = first || ")
                        .Append(Differs(part.Watched[i].Type, "this.Purr__kept_" + field, "this." + Escape(field))).Append(";\n");
                }
                text.Append("    if (!(").Append(string.Join(" | ", part.Watched.Select((w, i) => "changed" + i.ToString(CultureInfo.InvariantCulture)))).Append("))\n        return;\n");
                foreach (var watched in part.Watched)
                    text.Append("    this.Purr__kept_").Append(watched.Field.Name).Append(" = this.").Append(Escape(watched.Field.Name)).Append(";\n");
                foreach (var line in part.Kept)
                {
                    var follows = line.Values.Select(v => part.Watched.FindIndex(w => SymbolEqualityComparer.Default.Equals(w.Field, v.Field))).Distinct().OrderBy(i => i)
                        .Select(i => "changed" + i.ToString(CultureInfo.InvariantCulture));
                    var each = follows.ToList();
                    // One that follows every field runs whenever anything did change
                    if (each.Count == part.Watched.Count)
                        text.Append("    this.").Append(line.Name).Append("();\n");
                    else
                        text.Append("    if (").Append(string.Join(" | ", each)).Append(")\n        this.").Append(line.Name).Append("();\n");
                }
                text.Append("}\n\n");
                text.Append("void global::PurrNet.Cheetah.IShownKept.PurrShow(bool first) => this.Purr__Show(first);\n\n");
                // Whether a field a line follows changed, this class's and the ones' above it: what a class under this
                // one asks, whose pass over its objects must stop at a change of a field this class's lines follow
                string differs = string.Join(" | ", part.Watched.Select(w => Differs(w.Type, "this.Purr__kept_" + w.Field.Name, "this." + Escape(w.Field.Name))));
                text.Append("[global::System.ComponentModel.EditorBrowsable(global::System.ComponentModel.EditorBrowsableState.Never)]\n");
                text.Append("protected ").Append(part.KeptAbove ? "new " : "").Append("bool Purr__Stale() => ").Append(differs).Append(part.KeptAbove ? " | base.Purr__Stale()" : "").Append(";\n\n");
                // The same comparisons for every instance of the class the runner lists, in one call: the first
                // from `start` that PurrShow(false) has something to run for. `shown` is the class's own array
                // (IdentityClass<C>), so one cast reads each instance's fields with none of its own.
                text.Append("int global::PurrNet.Cheetah.IShownKept.PurrChanged(global::PurrNet.Cheetah.SimulatedIdentity[] shown, global::System.IntPtr[] rows, int start, int count)\n{\n");
                text.Append("    var all = (").Append(type).Append("[])shown;\n");
                text.Append("    for (int at = start; at < count; at++)\n    {\n");
                text.Append("        if (rows[at] == global::System.IntPtr.Zero)\n            continue;\n");
                text.Append("        var one = all[at];\n");
                // (a class under one with lines kept true asks that one's fields too, through the method above)
                text.Append("        if (").Append(part.KeptAbove ? "one.Purr__Stale()" : string.Join(" | ", part.Watched.Select(w => Differs(w.Type, "one.Purr__kept_" + w.Field.Name, "one." + Escape(w.Field.Name))))).Append(")\n            return at;\n");
                text.Append("    }\n    return count;\n}\n");
            }
            if (part.Called.Count > 0)
            {
                // The class's static [ViewCall]s, by the number each call sends: what the host calls with a made event
                // that names no entity (IdentityWeave.ViewCalls). The constants are the facts' numbers, as a View's are
                if (part.Once.Count + part.Kept.Count > 0)
                    text.Append('\n');
                foreach (var run in part.Called)
                    text.Append("const int ").Append(run.Name).Append(" = ").Append(run.Id.ToString(CultureInfo.InvariantCulture)).Append(";\n");
                text.Append('\n');
                text.Append(Hidden).Append('\n');
                text.Append("internal static bool Purr__Called(int line, ref global::PurrNet.Cheetah.ShownValues values)\n{\n");
                text.Append("    switch (line)\n    {\n");
                foreach (var run in part.Called)
                {
                    text.Append("        case ").Append(run.Name).Append(":\n            ").Append(Escape(run.Method.Name)).Append('(')
                        .Append(string.Join(", ", run.Handed.Select((v, i) => v.Cast + "values." + v.Reader + "(" + i.ToString(CultureInfo.InvariantCulture) + ")"))).Append(");\n            return true;\n");
                }
                text.Append("        default:\n            return false;\n    }\n}\n");
            }
            if (part.Quiet.Count > 0)
            {
                // The Inspector's listeners the match calls, which Unity would call again as a raise's shown line plays:
                // switched off as the object is first told its entity
                if (part.Once.Count + part.Kept.Count + part.Called.Count > 0)
                    text.Append('\n');
                text.Append("[global::System.ComponentModel.EditorBrowsable(global::System.ComponentModel.EditorBrowsableState.Never)]\n");
                text.Append("protected ").Append(part.QuietAbove ? "new " : "").Append("void Purr__Quiet()\n{\n");
                if (part.QuietAbove)
                    text.Append("    base.Purr__Quiet();\n");
                foreach (var quiet in part.Quiet)
                    text.Append("    global::PurrNet.Cheetah.ShownWired.Quiet(this.").Append(Escape(quiet.Field.Name)).Append(", typeof(")
                        .Append(quiet.Target.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat)).Append("), \"").Append(quiet.Method).Append("\");\n");
                text.Append("}\n\n");
                text.Append("void global::PurrNet.Cheetah.IShownWired.PurrQuiet() => this.Purr__Quiet();\n");
            }
            return text.ToString();
        }
    }
}
