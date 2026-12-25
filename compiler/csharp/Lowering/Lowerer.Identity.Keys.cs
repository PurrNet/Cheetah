// A key set in the Inspector.
//
// `public KeyCode useKey = KeyCode.E;` read as `Input.GetKeyDown(useKey)` is the usual way a Unity script lets a
// designer pick a key. The simulation's input sends the keys its code reads, a bit each, so a key the code can't name
// would be the whole keyboard every tick. A field of a simulated class can only be the keys it is given by name: the
// one it is declared with, those the game's code assigns it (`useKey = KeyCode.F;`) and those Unity saved for its
// objects in the project's prefabs and scenes. So the read is a function of the field's own with a `switch` over those
// keys alone, `UnityEngine.Keys.<class>.<field>.Down(devices, door.useKey)`, and the input sends those keys and no other.
//
// Where the C# is a folder's (`purr-cs <folder>`), the lowering knows every key the field can be and writes the
// functions itself, after the game's code. In a Unity project the objects' keys are the build's to know: the lowering
// writes the call alone, its facts file lists each field with the keys its code names and the reads it makes, and
// purr's build (compiler/cli/unity_keys.inc) writes the same functions into Unity.purr with the keys the prefabs and
// scenes give the field too, as it writes the tags.
//
// A key field is an `int` in the simulation, Unity's `KeyCode` number, as a `KeyCode` everywhere is. Code that gives a
// field the code reads as a key anything but a key by name (a local, a parameter, another field, a number worked out)
// is a key chosen while the game runs, and refused with what to write.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        sealed class KeyField
        {
            public IFieldSymbol Field;
            public int? Declared;                                     // The key it is declared with, where its class is this assembly's
            public SyntaxNode DeclaredAt;                             // ...and where (its initializer, or its name for none)
            public readonly SortedSet<int> Assigned = new SortedSet<int>(); // The keys the code gives it by name
            public readonly List<SyntaxNode> Chosen = new List<SyntaxNode>(); // Where the code gives it anything else
            public readonly List<(int Code, SyntaxNode At)> Named = new List<(int, SyntaxNode)>(); // Each key by name, where
            public readonly SortedSet<string> Edges = new SortedSet<string>(StringComparer.Ordinal); // "down", "pressed", "up"
            public SyntaxNode ReadAt;                                 // The first read, which a refusal names
        }

        readonly Dictionary<IFieldSymbol, KeyField> keyFields = new Dictionary<IFieldSymbol, KeyField>(SymbolEqualityComparer.Default);
        bool keysStudied;

        const string KeySpace = "UnityEngine.Keys";

        static bool IsKeyCode(ITypeSymbol type) => type is INamedTypeSymbol named && named.Name == "KeyCode" && named.TypeKind == TypeKind.Enum && IsUnity(named);

        // The field of a simulated class a key read names (`useKey`, `door.useKey`), or null
        IFieldSymbol KeyFieldOf(ExpressionSyntax key) =>
            model.GetSymbolInfo(Strip(key)).Symbol is IFieldSymbol field && !field.IsStatic && !field.IsConst && IsKeyCode(field.Type) && IsIdentity(field.ContainingType)
                ? field.OriginalDefinition : null;

        KeyField KeyFieldNamed(IFieldSymbol field)
        {
            if (!keyFields.TryGetValue(field, out var found))
                keyFields[field] = found = new KeyField { Field = field };
            return found;
        }

        // The functions' names: the field's own namespace, a function for each way it is read
        static string KeyFunctions(IFieldSymbol field) => KeySpace + "." + Qualified(field.ContainingType) + "." + field.Name;

        static string KeyEdgeName(string edge) => edge == "pressed" ? "Held" : edge == "down" ? "Down" : "Up";

        // `Input.GetKeyDown(useKey)`: the field's function, handed the devices and the field
        string KeyFieldRead(InvocationExpressionSyntax call, ExpressionSyntax key, IFieldSymbol field, string edge, string what)
        {
            var record = KeyFieldNamed(field);
            record.Edges.Add(edge);
            record.ReadAt = record.ReadAt ?? call;
            string devices = DevicesHere(call, what);
            return devices == null ? "default" : KeyFunctions(field) + "." + KeyEdgeName(edge) + "(" + devices + ", " + Expression(key) + ")";
        }

        // ---- What each field can be ----

        // The keys of an expression the code gives a key field: a key by name (a constant), or each side of a `?:` of
        // them. False for anything else.
        static bool NamedKeys(ExpressionSyntax e, CachedModel m, List<(int, SyntaxNode)> into)
        {
            e = Strip(e);
            var constant = m.GetConstantValue(e);
            if (constant.HasValue && constant.Value != null)
            {
                into.Add((Convert.ToInt32(constant.Value, CultureInfo.InvariantCulture), e));
                return true;
            }
            return e is ConditionalExpressionSyntax either && NamedKeys(either.WhenTrue, m, into) && NamedKeys(either.WhenFalse, m, into);
        }

        // Every KeyCode field of the game's simulated classes and every one its code reads as a key, with what it is
        // declared with, what the code gives it and where; then what is refused of the fields read as keys. Once, after
        // the code is written (the reads are found as it is).
        void KeysStudy()
        {
            if (keysStudied)
                return;
            keysStudied = true;
            foreach (var record in identityRecords)
                foreach (var field in record.Fields)
                    if (field.Member is IFieldSymbol member && field.Kind == "state" && IsKeyCode(member.Type))
                    {
                        var key = KeyFieldNamed(member.OriginalDefinition);
                        var declarator = member.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>().FirstOrDefault();
                        key.Declared = 0;
                        key.DeclaredAt = declarator;
                        if (declarator?.Initializer?.Value is ExpressionSyntax value)
                        {
                            var named = new List<(int, SyntaxNode)>();
                            if (NamedKeys(value, ModelOf(value), named))
                            {
                                key.Declared = named[0].Item1;
                                key.DeclaredAt = value;
                                key.Named.AddRange(named);
                            }
                            else
                                key.Chosen.Add(value);
                        }
                    }
            if (keyFields.Count == 0)
                return;
            foreach (var tree in GameTrees(keyFields.Keys.Select(f => f.Name)))
            {
                var m = ModelOf(tree);
                foreach (var node in tree.AllOf<AssignmentExpressionSyntax, PostfixUnaryExpressionSyntax, PrefixUnaryExpressionSyntax, ArgumentSyntax>())
                {
                    ExpressionSyntax place = node is AssignmentExpressionSyntax a ? a.Left
                        : node is PostfixUnaryExpressionSyntax post ? post.Operand
                        : node is PrefixUnaryExpressionSyntax pre && (pre.IsKind(SyntaxKind.PreIncrementExpression) || pre.IsKind(SyntaxKind.PreDecrementExpression)) ? pre.Operand
                        : node is ArgumentSyntax handed && !handed.RefKindKeyword.IsKind(SyntaxKind.None) ? handed.Expression : null;
                    if (place == null || !(m.GetSymbolInfo(Strip(place)).Symbol is IFieldSymbol field) || !keyFields.TryGetValue(field.OriginalDefinition, out var key))
                        continue;
                    var named = new List<(int, SyntaxNode)>();
                    if (node is AssignmentExpressionSyntax given && given.IsKind(SyntaxKind.SimpleAssignmentExpression) && NamedKeys(given.Right, m, named))
                    {
                        foreach (var (code, _) in named)
                            key.Assigned.Add(code);
                        key.Named.AddRange(named);
                    }
                    else
                        key.Chosen.Add(node);
                }
            }
            // What is refused is refused of a field the code reads as a key: another is a number like any other
            var codes = compilation.GetTypeByMetadataName("UnityEngine.KeyCode");
            foreach (var key in keyFields.Values.Where(k => k.Edges.Count > 0))
            {
                string field = key.Field.ContainingType.Name + "." + key.Field.Name;
                foreach (var at in key.Chosen)
                    Report(at, "PCS0510", $"`{field}` is read as a key, so it can't be given one chosen while the game runs. {KeyKept}");
                foreach (var (code, at) in key.Named)
                    if (code != 0 && (codes == null || !(CodeName(codes, code) is string name) || KeyOf(name) == null))
                        Report(at, "PCS0510", $"`{Brief(at)}` isn't supported in simulated code, and `{field}` is read as a key. {KeysThere}");
            }
        }

        // What to use, said where a key is one the devices haven't
        const string KeysThere = "Use a keyboard key, `KeyCode.Mouse0` to `Mouse4`, or `KeyCode.JoystickButton0` to `JoystickButton9`.";

        // The keys a field can be where the C# is a folder's: what it is declared with and what its code gives it, by
        // Unity's numbers, with no `KeyCode.None` and none the devices have no key for (refused above)
        IEnumerable<int> KeysOf(KeyField key, INamedTypeSymbol codes) =>
            (key.Declared.HasValue ? new[] { key.Declared.Value } : Array.Empty<int>()).Concat(key.Assigned)
                .Where(code => code != 0 && CodeName(codes, code) is string name && KeyOf(name) != null).Distinct().OrderBy(code => code);

        // ---- What is written ----

        // The fields' functions, after the game's code, where the C# is a folder's; nothing in a Unity project, whose
        // build writes the same with the keys its objects are given too (unity_keys.inc). Either way the fields are
        // studied here, so what is refused is said.
        string KeyDeclarations()
        {
            KeysStudy();
            var codes = compilation.GetTypeByMetadataName("UnityEngine.KeyCode");
            var read = keyFields.Values.Where(k => k.Edges.Count > 0).OrderBy(k => KeyFunctions(k.Field), StringComparer.Ordinal).ToList();
            if (inProject || read.Count == 0 || codes == null)
                return "";
            var text = new StringBuilder();
            text.Append(KeyHeader);
            foreach (var key in read)
                text.Append(key == read[0] ? "" : "\n").Append(KeyNamespace(KeyFunctions(key.Field), key.Edges, KeysOf(key, codes).Select(code => (code, CodeName(codes, code), KeyOf(CodeName(codes, code))))));
            return text.ToString();
        }

        // What heads the functions, here and in the build's text (unity_keys.inc writes the same words)
        const string KeyHeader =
            "\n// The keys a KeyCode field of a simulated class can be: the one it is declared with, those its code gives it and\n" +
            "// those the Inspector gives its objects, each read as Unity reads the key; any other is never held\n";

        // One field's functions, a function for each way the code reads it: `switch` over the field's keys alone, so
        // the input sends those keys and no other
        static string KeyNamespace(string space, IEnumerable<string> edges, IEnumerable<(int Code, string Name, string Part)> keys)
        {
            var text = new StringBuilder();
            text.Append("namespace ").Append(space).Append("\n{\n");
            bool first = true;
            foreach (var edge in new[] { "pressed", "down", "up" }.Where(edges.Contains))
            {
                if (!first)
                    text.Append('\n');
                first = false;
                text.Append("    bool ").Append(KeyEdgeName(edge)).Append("(Devices devices, int key)\n    {\n        switch (key)\n        {\n");
                foreach (var (code, name, part) in keys)
                    text.Append("            case ").Append(code.ToString(CultureInfo.InvariantCulture)).Append(": return devices.").Append(part).Append('.').Append(edge).Append("; // KeyCode.").Append(name).Append('\n');
                text.Append("            default: return false;\n        }\n    }\n");
            }
            text.Append("}\n");
            return text.ToString();
        }

        // The facts file's keys: each KeyCode field of the assembly's simulated classes and each the code reads as a
        // key, with the key it is declared with (where its class is this assembly's), the keys the code gives it, how the
        // code reads it and where it is given a key chosen while the game runs; then every KeyCode the devices have, with
        // its name and the button it is, which the build reads a key an object is given by. Null where there is none.
        string KeyFacts(Func<string, string> path)
        {
            KeysStudy();
            var codes = compilation.GetTypeByMetadataName("UnityEngine.KeyCode");
            if (keyFields.Count == 0 || codes == null)
                return null;
            var json = new StringBuilder(",\n  \"keys\": [");
            bool first = true;
            foreach (var key in keyFields.Values.OrderBy(k => KeyFunctions(k.Field), StringComparer.Ordinal))
            {
                json.Append(first ? "\n" : ",\n").Append("    { \"class\": ").Append(Json(Qualified(key.Field.ContainingType))).Append(", \"field\": ").Append(Json(key.Field.Name))
                    .Append(", \"functions\": ").Append(Json(KeyFunctions(key.Field)));
                first = false;
                if (key.Declared.HasValue)
                    json.Append(", \"declared\": ").Append(key.Declared.Value.ToString(CultureInfo.InvariantCulture));
                json.Append(", \"assigned\": [").Append(string.Join(", ", key.Assigned.Select(c => c.ToString(CultureInfo.InvariantCulture)))).Append(']');
                json.Append(", \"reads\": [").Append(string.Join(", ", new[] { "pressed", "down", "up" }.Where(key.Edges.Contains).Select(Json))).Append(']');
                if (key.Chosen.FirstOrDefault() is SyntaxNode chosen)
                {
                    var span = chosen.GetLocation().GetLineSpan();
                    json.Append(", \"chosen\": { \"file\": ").Append(Json(path(span.Path))).Append(", \"line\": ").Append(span.StartLinePosition.Line + 1)
                        .Append(", \"code\": ").Append(Json(Brief(chosen))).Append(" }");
                }
                json.Append(" }");
            }
            json.Append("\n  ],\n  \"key_codes\": [");
            first = true;
            var seen = new HashSet<int>();
            foreach (var member in codes.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue))
            {
                int code = Convert.ToInt32(member.ConstantValue, CultureInfo.InvariantCulture);
                if (!(KeyOf(member.Name) is string part) || !seen.Add(code))
                    continue;
                json.Append(first ? "\n    " : ",\n    ").Append('[').Append(code.ToString(CultureInfo.InvariantCulture)).Append(", ").Append(Json(member.Name)).Append(", ").Append(Json(part)).Append(']');
                first = false;
            }
            json.Append("\n  ]");
            return json.ToString();
        }
    }
}
