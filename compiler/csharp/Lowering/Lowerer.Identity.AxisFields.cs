// A button or an axis named in the Inspector
//
// `public string fireButton = "Fire1";` read as `Input.GetButtonDown(fireButton)` is the usual way a Unity script lets a
// designer pick one of the Input Manager's names. The simulation's input sends what the code reads by name, so a field of
// a simulated class read as a name can be the names it is given by name: the one it is declared with, those the game's
// code assigns it (`fireButton = "Fire2";`) and those Unity saved for its objects in the project's prefabs and scenes.
// The field stays the text it is, and its read is a function of the field's own that tests the text against each of
// its names, `UnityEngine.AxisFields.<class>.<field>.Held/Down/Up/Raw(devices, name)`, each name read as a name written
// in the call is (Identity.Axes), written out in the function. A name it can't be is never held and is 0.
//
// Where the C# is a folder's the lowering writes the functions after the names', from the folder's Input Manager; in a
// Unity project the build writes them into Unity.purr with the names the objects are given too (compiler/cli/
// unity_input.inc), from what the facts file lists of each field ("axis_fields"), and refuses a name the project's
// Input Manager has none of.
//
// Code that gives a field read as a name anything but a name by name is a name chosen while the game runs, refused
// with what to write.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        sealed class AxisField
        {
            public IFieldSymbol Field;
            public string Declared;                                          // The name it is declared with, where its class is this assembly's and it has one
            public readonly SortedSet<string> Assigned = new SortedSet<string>(StringComparer.Ordinal); // The names the code gives it by name
            public readonly List<SyntaxNode> Chosen = new List<SyntaxNode>(); // Where the code gives it anything else
            public readonly SortedSet<string> Reads = new SortedSet<string>(StringComparer.Ordinal);   // "down", "held", "raw", "up"
            public SyntaxNode ReadAt;                                        // The first read, which a refusal names
        }

        readonly Dictionary<IFieldSymbol, AxisField> axisFields = new Dictionary<IFieldSymbol, AxisField>(SymbolEqualityComparer.Default);
        bool axisFieldsStudied;

        const string AxisFieldSpace = "UnityEngine.AxisFields";

        static string AxisFieldFunctions(IFieldSymbol field) => AxisFieldSpace + "." + Qualified(field.ContainingType) + "." + field.Name;

        // `Input.GetButtonDown(fireButton)`, `Input.GetAxisRaw(moveAxis)`: the name the field holds, read through the
        // field's function. `read` is "held", "down", "up" or "raw".
        string AxisFieldRead(InvocationExpressionSyntax call, ExpressionSyntax named, IFieldSymbol field, string read, string what)
        {
            if (!axisFields.TryGetValue(field, out var record))
                axisFields[field] = record = new AxisField { Field = field };
            record.Reads.Add(read);
            record.ReadAt = record.ReadAt ?? call;
            string devices = DevicesHere(call, what);
            return devices == null ? "default" : AxisFieldFunctions(field) + "." + AxisReadName(read) + "(" + devices + ", " + Expression(named) + ")";
        }

        // Every string field the code reads as a name, with what it is declared with and what the code gives it; then
        // what is refused. Once, after the code is written.
        void AxisFieldsStudy()
        {
            if (axisFieldsStudied)
                return;
            axisFieldsStudied = true;
            if (axisFields.Count == 0)
                return;
            foreach (var record in identityRecords)
                foreach (var field in record.Fields)
                    if (field.Member is IFieldSymbol member && axisFields.TryGetValue(member.OriginalDefinition, out var axisField))
                    {
                        var declarator = member.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>().FirstOrDefault();
                        if (!(declarator?.Initializer?.Value is ExpressionSyntax value))
                            continue;
                        var named = new List<string>();
                        if (NamedTags(value, ModelOf(value), named))
                            axisField.Declared = named.FirstOrDefault();
                        else
                            axisField.Chosen.Add(value);
                    }
            foreach (var tree in GameTrees(axisFields.Keys.Select(f => f.Name)))
            {
                var m = ModelOf(tree);
                foreach (var node in tree.AllOf<AssignmentExpressionSyntax, ArgumentSyntax>())
                {
                    ExpressionSyntax place = node is AssignmentExpressionSyntax a ? a.Left
                        : node is ArgumentSyntax handed && !handed.RefKindKeyword.IsKind(SyntaxKind.None) ? handed.Expression : null;
                    if (place == null || !(m.GetSymbolInfo(Strip(place)).Symbol is IFieldSymbol field) || !axisFields.TryGetValue(field.OriginalDefinition, out var axisField))
                        continue;
                    var named = new List<string>();
                    if (node is AssignmentExpressionSyntax given && given.IsKind(SyntaxKind.SimpleAssignmentExpression) && NamedTags(given.Right, m, named))
                        axisField.Assigned.UnionWith(named);
                    else
                        axisField.Chosen.Add(node);
                }
            }
            foreach (var axisField in axisFields.Values)
            {
                string field = axisField.Field.ContainingType.Name + "." + axisField.Field.Name;
                foreach (var at in axisField.Chosen)
                    Report(at, "PCS0510", $"`{field}` is read as an input name, so it can't be given one chosen while the game runs. Assign a literal (`{axisField.Field.Name} = \"Fire2\";`) or set it in the Inspector.");
                if (inProject)
                    continue;
                // Where the C# is a folder's, each name it is given is one of the folder's Input Manager
                foreach (var name in AxisFieldNames(axisField))
                {
                    var entries = ProjectAxes().Where(e => e.Name == name).ToList();
                    if (entries.Count == 0)
                        Report(axisField.ReadAt, "PCS0510", $"`{field}` is given \"{name}\", which isn't in {AxesSource}. {AxisNamesThere(ProjectAxes())}");
                    else if (axisField.Reads.Any(r => r != "raw") && AxisAsButton(entries))
                        Report(axisField.ReadAt, "PCS0510", $"`{field}` is read as a button, but \"{name}\" is an axis. Give it a button's name, or read the axis with `Input.GetAxisRaw`.");
                }
            }
        }

        // The names a field can be where the C# is a folder's: what it is declared with and what its code gives it
        static IEnumerable<string> AxisFieldNames(AxisField axisField) =>
            (axisField.Declared != null ? new[] { axisField.Declared } : Array.Empty<string>()).Concat(axisField.Assigned).Distinct().OrderBy(n => n, StringComparer.Ordinal);

        // What heads the fields' functions, here and in the build's text (unity_input.inc writes the same words)
        const string AxisFieldHeader =
            "\n// The Input Manager's names a string field of a simulated class read as one can be: the one it is declared with, those\n" +
            "// its code gives it and those the Inspector gives its objects, each read as the name is; any other is never held\n";

        // The fields' functions, after the names', where the C# is a folder's
        string AxisFieldDeclarations()
        {
            var text = new StringBuilder();
            if (axisFields.Count == 0)
                return "";
            text.Append(AxisFieldHeader);
            bool first = true;
            foreach (var axisField in axisFields.Values.OrderBy(f => AxisFieldFunctions(f.Field), StringComparer.Ordinal))
            {
                var faults = new List<string>();
                var names = AxisFieldNames(axisField).Select(n => (n, (IList<AxisEntry>)ProjectAxes().Where(e => e.Name == n).ToList())).Where(n => n.Item2.Count > 0).ToList();
                text.Append(first ? "" : "\n").Append(AxisFieldNamespace(AxisFieldFunctions(axisField.Field), axisField.Reads, names, faults));
                first = false;
                foreach (var fault in faults.Distinct())
                    Report(axisField.ReadAt, "PCS0510", $"{AxesSource} {fault}");
            }
            return text.ToString();
        }

        // One field's functions, a function for each way the code reads it, testing the text against each name it can
        // be (in their order) and reading that name's entries there. The same text as the build's (unity_input.inc,
        // axis_field_namespace).
        static string AxisFieldNamespace(string functions, ICollection<string> reads, IList<(string Name, IList<AxisEntry> Entries)> names, List<string> faults)
        {
            var text = new StringBuilder();
            text.Append("namespace ").Append(functions).Append("\n{\n");
            bool first = true;
            foreach (var (read, edge) in AxisEdges)
            {
                if (!reads.Contains(read))
                    continue;
                text.Append(first ? "" : "\n").Append("    bool ").Append(AxisReadName(read)).Append("(Devices devices, string name)\n    {\n");
                foreach (var (name, entries) in names)
                    text.Append("        if (name == ").Append(Quote(name)).Append(") return ").Append(AxisEdge(entries, edge, faults)).Append(";\n");
                text.Append("        return false;\n    }\n");
                first = false;
            }
            if (reads.Contains("raw"))
            {
                text.Append(first ? "" : "\n").Append("    float Raw(Devices devices, string name)\n    {\n");
                foreach (var (name, entries) in names)
                {
                    string body = AxisRawBody(entries, faults, "            ");
                    if (body.IndexOf('\n') == body.Length - 1)
                        text.Append("        if (name == ").Append(Quote(name)).Append(") ").Append(body.TrimStart());
                    else
                        text.Append("        if (name == ").Append(Quote(name)).Append(")\n        {\n").Append(body).Append("        }\n");
                }
                text.Append("        return 0.0;\n    }\n");
            }
            text.Append("}\n");
            return text.ToString();
        }

        // The facts file's fields read as names: each with the name it is declared with (where its class is this
        // assembly's), the names the code gives it, how the code reads it and where it first does, and where it is given
        // a name chosen while the game runs. Empty where there is none.
        string AxisFieldFacts(Func<string, string> path)
        {
            var json = new StringBuilder();
            bool first = true;
            foreach (var axisField in axisFields.Values.OrderBy(f => AxisFieldFunctions(f.Field), StringComparer.Ordinal))
            {
                var span = axisField.ReadAt.GetLocation().GetLineSpan();
                json.Append(first ? "\n" : ",\n").Append("    { \"class\": ").Append(Json(Qualified(axisField.Field.ContainingType))).Append(", \"field\": ").Append(Json(axisField.Field.Name))
                    .Append(", \"functions\": ").Append(Json(AxisFieldFunctions(axisField.Field)));
                first = false;
                if (axisField.Declared != null)
                    json.Append(", \"declared\": ").Append(Json(axisField.Declared));
                json.Append(", \"assigned\": [").Append(string.Join(", ", axisField.Assigned.Select(Json))).Append(']')
                    .Append(", \"reads\": [").Append(string.Join(", ", new[] { "held", "down", "up", "raw" }.Where(axisField.Reads.Contains).Select(Json))).Append(']')
                    .Append(", \"file\": ").Append(Json(path(span.Path))).Append(", \"line\": ").Append(span.StartLinePosition.Line + 1)
                    .Append(", \"code\": ").Append(Json(Brief(axisField.ReadAt)));
                if (axisField.Chosen.FirstOrDefault() is SyntaxNode chosen)
                {
                    var at = chosen.GetLocation().GetLineSpan();
                    json.Append(", \"chosen\": { \"file\": ").Append(Json(path(at.Path))).Append(", \"line\": ").Append(at.StartLinePosition.Line + 1)
                        .Append(", \"code\": ").Append(Json(Brief(chosen))).Append(" }");
                }
                json.Append(" }");
            }
            return json.ToString();
        }
    }
}
