// A tag set in the Inspector.
//
// `public string targetTag = "Enemy";` asked as `other.CompareTag(targetTag)` is the usual way a Unity script lets a
// designer pick a tag. The simulation knows a tag as it knows a component, when the code is compiled, so a field of a
// simulated class read as a tag can be the tags it is given by name: the one it is declared with, those the game's code
// assigns it (`targetTag = "Boss";`) and those Unity saved for its objects in the project's prefabs and scenes, each a
// tag the game's code names. The field is kept as which of them it holds, a number (Identity.TagSearch, which also
// writes a search by it), and asking it is a function of the field's own that picks among its tags,
// `UnityEngine.TagFields.<class>.<field>`: `Has(world, entity, tag)` for `CompareTag` and `tag ==`, and
// `Set(entity, tag)` for `tag = targetTag`. A field of another assembly's class stays text, and its functions test it.
//
// Where the C# is a folder's the lowering writes the functions after the tags; in a Unity project the build writes
// them into Unity.purr with the tags the objects are given too (compiler/cli/unity_keys.inc), from what the facts
// file lists of each field ("tag_fields"). The tags it names are tags the code names ("tags"), so the build gives
// their components to the objects Unity has under them.
//
// Code that gives a field read as a tag anything but a tag by name is a tag chosen while the game runs, refused with
// what to write.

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
        sealed class TagField
        {
            public IFieldSymbol Field;
            public string Declared;                                          // The tag it is declared with, where its class is this assembly's and it has one
            public readonly SortedSet<string> Assigned = new SortedSet<string>(StringComparer.Ordinal); // The tags the code gives it by name
            public readonly List<SyntaxNode> Chosen = new List<SyntaxNode>(); // Where the code gives it anything else
            public bool Asked, Set;                                          // Whether the code asks an entity for it, and sets an object's tag to it
            public SyntaxNode ReadAt;                                        // The first of either, which a refusal names
        }

        readonly Dictionary<IFieldSymbol, TagField> tagFields = new Dictionary<IFieldSymbol, TagField>(SymbolEqualityComparer.Default);
        bool tagFieldsStudied;

        const string TagFieldSpace = "UnityEngine.TagFields";

        // The field of a simulated class a tag is named by (`targetTag`, `spawner.targetTag`), or null
        IFieldSymbol TagFieldOf(ExpressionSyntax e) =>
            model.GetSymbolInfo(Strip(e)).Symbol is IFieldSymbol field && !field.IsStatic && !field.IsConst && field.Type.SpecialType == SpecialType.System_String
                && IsIdentity(field.ContainingType) ? field.OriginalDefinition : null;

        TagField TagFieldNamed(IFieldSymbol field)
        {
            if (!tagFields.TryGetValue(field, out var found))
                tagFields[field] = found = new TagField { Field = field };
            return found;
        }

        static string TagFieldFunctions(IFieldSymbol field) => TagFieldSpace + "." + Qualified(field.ContainingType) + "." + field.Name;

        // `x.CompareTag(targetTag)`, `x.tag == targetTag`: whether the entity has the tag the field holds
        string TagFieldAsked(SyntaxNode at, ExpressionSyntax receiver, ExpressionSyntax named, IFieldSymbol field, bool has)
        {
            var record = TagFieldNamed(field);
            record.Asked = true;
            record.ReadAt = record.ReadAt ?? at;
            return (has ? "" : "!") + TagFieldFunctions(field) + ".Has(" + code.WorldName + ", " + On(receiver) + ", " + TagNumber(named) + ")";
        }

        // `x.tag = targetTag;`: the object's tag is the one the field holds, every other taken off
        string TagFieldSet(SyntaxNode at, ExpressionSyntax receiver, ExpressionSyntax named, IFieldSymbol field)
        {
            var record = TagFieldNamed(field);
            record.Set = true;
            record.ReadAt = record.ReadAt ?? at;
            return TagFieldFunctions(field) + ".Set(" + On(receiver) + ", " + TagNumber(named) + ")";
        }

        // The tags of an expression the code gives a tag field: a tag by name (a constant), or each side of a `?:` of
        // them. False for anything else. The empty text and null are no tag.
        static bool NamedTags(ExpressionSyntax e, CachedModel m, List<string> into)
        {
            e = Strip(e);
            var constant = m.GetConstantValue(e);
            if (constant.HasValue && (constant.Value == null || constant.Value is string))
            {
                if (constant.Value is string tag && tag.Length > 0)
                    into.Add(tag);
                return true;
            }
            return e is ConditionalExpressionSyntax either && NamedTags(either.WhenTrue, m, into) && NamedTags(either.WhenFalse, m, into);
        }

        // Every string field of the game's simulated classes the code reads as a tag, with what it is declared with
        // and what the code gives it; each of those tags is a tag the code names (set where the field sets an object's
        // tag); then what is refused. Once, after the code is written, before the tags are.
        void TagFieldsStudy()
        {
            if (tagFieldsStudied)
                return;
            tagFieldsStudied = true;
            if (tagFields.Count == 0)
                return;
            foreach (var record in identityRecords)
                foreach (var field in record.Fields)
                    if (field.Member is IFieldSymbol member && tagFields.TryGetValue(member.OriginalDefinition, out var tagField))
                    {
                        var declarator = member.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>().FirstOrDefault();
                        if (!(declarator?.Initializer?.Value is ExpressionSyntax value))
                            continue;
                        var named = new List<string>();
                        if (NamedTags(value, ModelOf(value), named))
                            tagField.Declared = named.FirstOrDefault();
                        else
                            tagField.Chosen.Add(value);
                    }
            foreach (var tree in GameTrees(tagFields.Keys.Select(f => f.Name)))
            {
                var m = ModelOf(tree);
                foreach (var node in tree.AllOf<AssignmentExpressionSyntax, ArgumentSyntax>())
                {
                    ExpressionSyntax place = node is AssignmentExpressionSyntax a ? a.Left
                        : node is ArgumentSyntax handed && !handed.RefKindKeyword.IsKind(SyntaxKind.None) ? handed.Expression : null;
                    if (place == null || !(m.GetSymbolInfo(Strip(place)).Symbol is IFieldSymbol field) || !tagFields.TryGetValue(field.OriginalDefinition, out var tagField))
                        continue;
                    var named = new List<string>();
                    if (node is AssignmentExpressionSyntax given && given.IsKind(SyntaxKind.SimpleAssignmentExpression) && NamedTags(given.Right, m, named))
                        tagField.Assigned.UnionWith(named);
                    else
                        tagField.Chosen.Add(node);
                }
            }
            foreach (var tagField in tagFields.Values)
            {
                string field = tagField.Field.ContainingType.Name + "." + tagField.Field.Name;
                foreach (var at in tagField.Chosen)
                    Report(at, "PCS0538", $"`{Brief(at)}` gives `{field}` a tag chosen while the game runs, but `{Brief(tagField.ReadAt)}` needs a constant one. Assign tags by name: `{TagFieldPicked(at, tagField) ?? tagField.Field.Name + " = \"Boss\";"}`. To switch between tags, keep an enum field and test each tag by name.");
                foreach (var tag in TagsOf(tagField))
                    TagComponent(tag, tagField.Set);
            }
        }

        // The tags a field can be where the C# is a folder's: what it is declared with and what its code gives it
        static IEnumerable<string> TagsOf(TagField tagField) =>
            (tagField.Declared != null ? new[] { tagField.Declared } : Array.Empty<string>()).Concat(tagField.Assigned).Distinct().OrderBy(tag => tag, StringComparer.Ordinal);

        // The fields' functions, after the tags, where the C# is a folder's; nothing in a Unity project, whose build
        // writes the same with the tags its objects are given too (unity_keys.inc)
        string TagFieldDeclarations()
        {
            TagFieldsStudy();
            if (inProject || tagFields.Count == 0)
                return "";
            var text = new StringBuilder();
            bool first = true;
            // (a field the code only searches by has no functions: Identity.TagSearch)
            foreach (var tagField in tagFields.Values.Where(t => t.Asked || t.Set).OrderBy(t => TagFieldFunctions(t.Field), StringComparer.Ordinal))
            {
                text.Append(first ? TagFieldHeader : "\n").Append(TagFieldNamespace(TagFieldFunctions(tagField.Field), tagField.Asked, tagField.Set, TagsOf(tagField), numberedTags.Contains(tagField.Field)));
                first = false;
            }
            return text.ToString();
        }

        // What heads the functions, here and in the build's text (unity_keys.inc writes the same words)
        const string TagFieldHeader =
            "\n// The tags a string field of a simulated class read as a tag can be: the one it is declared with, those its code gives it\n" +
            "// and those the Inspector gives its objects; an entity has none of the others\n";

        // One field's functions: `Has` where the code asks an entity for the field's tag, `Set` where it sets an
        // object's tag to it, each a section for each of the field's tags alone. A field kept as a number (`number`,
        // Identity.TagSearch) is a `switch` of the tags' members; one of another assembly's class tests its text.
        string TagFieldNamespace(string space, bool asked, bool set, IEnumerable<string> tagsOf, bool number)
        {
            var list = tagsOf.ToList();
            var text = new StringBuilder();
            string type = number ? TagEnum : "string";
            text.Append("namespace ").Append(space).Append("\n{\n");
            if (asked)
            {
                text.Append("    bool Has(World world, Entity entity, ").Append(type).Append(" tag)\n    {\n");
                if (number && list.Count > 0)
                    text.Append("        switch (tag)\n        {\n");
                foreach (var tag in list)
                    text.Append(number ? "            case " + TagEnum + "." + TagIdentifier(tag) + ": return" : "        if (tag == " + Quote(tag) + ") return")
                        .Append(" world.Has<").Append(TagSpace).Append('.').Append(TagIdentifier(tag)).Append(">(entity);\n");
                if (number && list.Count > 0)
                    text.Append("        }\n");
                text.Append("        return false;\n    }\n");
            }
            if (set)
            {
                text.Append(asked ? "\n" : "").Append("    void Set(Entity entity, ").Append(type).Append(" tag)\n    {\n");
                if (number && list.Count > 0)
                    text.Append("        switch (tag)\n        {\n");
                foreach (var tag in list)
                    text.Append(number ? "            case " + TagEnum + "." + TagIdentifier(tag) + ": " : "        if (tag == " + Quote(tag) + ") ")
                        .Append(TagSetSpace).Append('.').Append(TagIdentifier(tag)).Append(number ? "(entity); break;\n" : "(entity);\n");
                if (number && list.Count > 0)
                    text.Append("        }\n");
                text.Append("    }\n");
            }
            text.Append("}\n");
            return text.ToString();
        }

        // The facts file's tag fields: each string field the code reads as a tag, with the tag it is declared with
        // (where its class is this assembly's), the tags the code gives it, how the code reads it and where it is given
        // a tag chosen while the game runs. Null where there is none.
        string TagFieldFacts(Func<string, string> path)
        {
            TagFieldsStudy();
            if (tagFields.Count == 0)
                return null;
            var json = new StringBuilder(",\n  \"tag_fields\": [");
            bool first = true;
            foreach (var tagField in tagFields.Values.OrderBy(t => TagFieldFunctions(t.Field), StringComparer.Ordinal))
            {
                json.Append(first ? "\n" : ",\n").Append("    { \"class\": ").Append(Json(Qualified(tagField.Field.ContainingType))).Append(", \"field\": ").Append(Json(tagField.Field.Name))
                    .Append(", \"functions\": ").Append(Json(TagFieldFunctions(tagField.Field)));
                first = false;
                if (tagField.Declared != null)
                    json.Append(", \"declared\": ").Append(Json(tagField.Declared));
                json.Append(", \"assigned\": [").Append(string.Join(", ", tagField.Assigned.Select(Json))).Append(']');
                json.Append(", \"reads\": [").Append(string.Join(", ", new[] { tagField.Asked ? "has" : null, tagField.Set ? "set" : null }.Where(r => r != null).Select(Json))).Append(']');
                json.Append(TagFieldFactsMore(tagField.Field)); // Kept as a number, and searched by (Identity.TagSearch)
                if (tagField.Chosen.FirstOrDefault() is SyntaxNode chosen)
                {
                    var span = chosen.GetLocation().GetLineSpan();
                    json.Append(", \"chosen\": { \"file\": ").Append(Json(path(span.Path))).Append(", \"line\": ").Append(span.StartLinePosition.Line + 1)
                        .Append(", \"code\": ").Append(Json(Brief(chosen))).Append(" }");
                }
                json.Append(" }");
            }
            json.Append("\n  ]");
            return json.ToString();
        }
    }
}
