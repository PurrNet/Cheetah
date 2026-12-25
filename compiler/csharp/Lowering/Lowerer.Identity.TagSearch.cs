// A tag field kept as a number, and a search by the tag a field holds
//
// A string field of a simulated class read as a tag (`public string enemyTag = "Enemy";`, Identity.TagFields) can be
// only a tag the game's code names: the tags a project has are a closed set, known when the code is compiled. So the
// field is kept as which of them it holds, a number: `UnityEngine.Tag`, an enum with a member for every tag the code
// names and 0 for none (`null` and `""`). The enum is declared with the tags' components, by the lowering where the C#
// is a folder's and by the build in a Unity project, from the tags every assembly's facts list: each side names a tag's
// member by the tag, so they agree whatever its number. Asking an entity for the field's tag, setting an object's tag
// to it and comparing it with a tag by name compare numbers; read as text it is the tag's name (`UnityEngine.TagName`).
//
// A search by it (`GameObject.FindGameObjectsWithTag(enemyTag)`, `FindWithTag`, `FindGameObjectWithTag`) is a query of
// each tag the field can hold, picked by the field: the method is handed a query of each tag its assembly's code names,
// and a function goes through the one the field holds. The lowering can't know what the Inspector gives the field, and
// the build can't hand a method another query, so a search goes through the tags its assembly's code names, which the
// facts list ("searched") for the build to hold every object's value to (unity_keys.inc). In a game of one assembly
// that is the rule the build already had: an Inspector value is a tag the code names.
//
// A field whose class is another assembly's stays the text it is in that assembly's component, which this one doesn't
// write: it is asked, set and searched by its text, as before.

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
        const string TagEnum = "UnityEngine.Tag", TagNameFunction = "UnityEngine.TagName";

        // Every tag the assembly's code names where it asks for, sets, searches by or compares one, found before any
        // method is studied: the tags a search by a field goes through
        readonly SortedSet<string> scannedTags = new SortedSet<string>(StringComparer.Ordinal);
        // The fields read as tags whose class is this assembly's, kept as numbers, and those a search names
        readonly HashSet<IFieldSymbol> numberedTags = new HashSet<IFieldSymbol>(SymbolEqualityComparer.Default);
        readonly HashSet<IFieldSymbol> searchedTagFields = new HashSet<IFieldSymbol>(SymbolEqualityComparer.Default);
        // The reads of such a field being written as its number, where it is asked for, set, compared or searched by
        readonly HashSet<SyntaxNode> tagNumbers = new HashSet<SyntaxNode>();

        // The field of a simulated class a tag is named by, in any file's model (Identity.TagFields, `TagFieldOf`)
        static IFieldSymbol TagFieldIn(ExpressionSyntax e, CachedModel m) =>
            m.GetSymbolInfo(Strip(e)).Symbol is IFieldSymbol field && !field.IsStatic && !field.IsConst && field.Type.SpecialType == SpecialType.System_String
                && IsIdentity(field.ContainingType) ? field.OriginalDefinition : null;

        static bool TagCalled(InvocationExpressionSyntax call)
        {
            string called = (call.Expression as SimpleNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText;
            return called == "CompareTag" || called == "FindWithTag" || called == "FindGameObjectWithTag" || called == "FindGameObjectsWithTag";
        }

        // What a place is named, `tag` or `other.tag`; null for what is no name
        static string PlaceName(ExpressionSyntax e) => Strip(e) switch
        {
            IdentifierNameSyntax name => name.Identifier.ValueText,
            MemberAccessExpressionSyntax on => on.Name.Identifier.ValueText,
            _ => null,
        };

        // What an object's `tag` is compared with; null for a comparison of no tag
        static ExpressionSyntax ComparedTag(BinaryExpressionSyntax b, CachedModel m) =>
            PlaceName(b.Left) == "tag" && IsTagProperty(m.GetSymbolInfo(Strip(b.Left)).Symbol) ? Strip(b.Right)
            : PlaceName(b.Right) == "tag" && IsTagProperty(m.GetSymbolInfo(Strip(b.Right)).Symbol) ? Strip(b.Left) : null;

        // The fields read as tags and the tags the code names, before any method is studied: a field read as a tag is
        // declared as a number, and a method that searches by one is handed a query of each tag. A field is read as a
        // tag where the simulation's code does (OnSimulation), as the lowering writes it; a tag named anywhere in the
        // assembly's code is one a search can go through.
        void TagScan()
        {
            var given = new List<(IFieldSymbol Field, ExpressionSyntax Value, CachedModel Model)>();
            foreach (var tree in GameTrees("tag", "CompareTag", "FindWithTag", "FindGameObjectWithTag", "FindGameObjectsWithTag"))
            {
                CachedModel m = null;
                foreach (var node in tree.AllOf<InvocationExpressionSyntax, BinaryExpressionSyntax, AssignmentExpressionSyntax>())
                {
                    ExpressionSyntax named = null;
                    bool set = false, searched = false;
                    switch (node)
                    {
                        case InvocationExpressionSyntax call when call.ArgumentList.Arguments.Count == 1 && TagCalled(call):
                        {
                            m ??= ModelOf(tree);
                            if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                                continue;
                            var search = SearchOf(method);
                            searched = search == Search.FirstTagged || search == Search.AllTagged;
                            if (!searched && !IsCompareTag((method.ReducedFrom ?? method).OriginalDefinition))
                                continue;
                            named = call.ArgumentList.Arguments[0].Expression;
                            break;
                        }
                        case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                        {
                            m ??= ModelOf(tree);
                            named = ComparedTag(b, m);
                            if (named == null)
                                continue;
                            break;
                        }
                        case AssignmentExpressionSyntax a when a.IsKind(SyntaxKind.SimpleAssignmentExpression):
                        {
                            m ??= ModelOf(tree);
                            if (PlaceName(a.Left) != "tag" || !IsTagProperty(m.GetSymbolInfo(Strip(a.Left)).Symbol))
                                continue;
                            named = a.Right;
                            set = true;
                            break;
                        }
                        default:
                            continue;
                    }
                    if (TagFieldIn(named, m) is IFieldSymbol field)
                    {
                        if (!OnSimulation(node, m))
                            continue;
                        var record = TagFieldNamed(field);
                        record.Asked |= !set && !searched;
                        record.Set |= set;
                        record.ReadAt ??= node;
                        if (searched)
                            searchedTagFields.Add(field);
                    }
                    else
                    {
                        var tags = new List<string>();
                        if (NamedTags(named, m, tags))
                            scannedTags.UnionWith(tags);
                    }
                }
            }
            foreach (var tagField in tagFields.Values)
            {
                var field = tagField.Field;
                // Another assembly's class keeps the field as text, in the component that assembly declares
                if (field.DeclaringSyntaxReferences.Length == 0)
                    continue;
                numberedTags.Add(field);
                var declarator = field.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>().FirstOrDefault();
                if (declarator?.Initializer?.Value is ExpressionSyntax value)
                    given.Add((field, value, ModelOf(value)));
            }
            // A tag such a field is given, or is compared with by name, is one its number may be
            var read = new HashSet<string>(tagFields.Keys.Select(f => f.Name), StringComparer.Ordinal);
            foreach (var tree in GameTrees(read))
            {
                var m = ModelOf(tree);
                foreach (var node in tree.AllOf<AssignmentExpressionSyntax, BinaryExpressionSyntax>())
                    if (node is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                    {
                        if (names(a.Left) && TagFieldIn(a.Left, m) is IFieldSymbol to)
                            given.Add((to, a.Right, m));
                    }
                    else if (node is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (names(b.Left) || names(b.Right)) && ComparedTag(b, m) == null)
                    {
                        if (PlaceName(b.Left) != null && TagFieldIn(b.Left, m) is IFieldSymbol l)
                            given.Add((l, Strip(b.Right), m));
                        else if (PlaceName(b.Right) != null && TagFieldIn(b.Right, m) is IFieldSymbol r)
                            given.Add((r, Strip(b.Left), m));
                    }
            }
            bool names(ExpressionSyntax e) => PlaceName(e) is string name && read.Contains(name);
            foreach (var (field, value, m) in given)
            {
                var tags = new List<string>();
                if (tagFields.ContainsKey(field) && NamedTags(value, m, tags))
                    scannedTags.UnionWith(tags);
            }
        }

        bool NumberedTag(ExpressionSyntax e) => numberedTags.Count > 0 && TagFieldOf(e) is IFieldSymbol field && numberedTags.Contains(field);

        // A tag by name as a value of the enum: its member, which makes it a tag the code names
        string TagMember(string tag)
        {
            TagComponent(tag);
            return TagEnum + "." + TagIdentifier(tag);
        }

        // The field's number itself, written where the code reads it as a tag
        string TagNumber(ExpressionSyntax e)
        {
            var field = Strip(e);
            tagNumbers.Add(field);
            try
            {
                return Expression(e);
            }
            finally
            {
                tagNumbers.Remove(field);
            }
        }

        // A value given to a field kept as a number: a tag by name is its member, the empty text and `null` none,
        // either side of a `?:` the same, and another such field its number. Anything else is a tag chosen while the
        // game runs, refused where the fields are studied (Identity.TagFields), and `default` here.
        string TagValue(ExpressionSyntax e)
        {
            var value = model.GetConstantValue(Strip(e));
            if (value.HasValue && (value.Value == null || value.Value is string))
                return value.Value is string tag && tag.Length > 0 ? TagMember(tag) : "default";
            if (Strip(e) is ConditionalExpressionSyntax either)
                return Expression(either.Condition) + " ? " + TagValue(either.WhenTrue) + " : " + TagValue(either.WhenFalse);
            if (NumberedTag(e))
                return TagNumber(e);
            return "default";
        }

        // ---- Where a field kept as a number is written ----

        // The type the component declares it with, and its default: the tag it is declared with, or none. Null for
        // any other field (Lowerer.Declarations.cs, `FieldOf`).
        string TagFieldType(ISymbol member) => member is IFieldSymbol field && numberedTags.Contains(field.OriginalDefinition) ? TagEnum : null;

        string TagFieldDefault(ISymbol member, ExpressionSyntax initializer) => TagFieldType(member) != null ? TagValue(initializer) : null;

        // A read of such a field anywhere else is its tag's name, as text; the value given to one where it is assigned
        // is a tag's member (Lowerer.Expressions.cs, `Unconverted`). Null for any other expression.
        string TagFieldWritten(ExpressionSyntax e)
        {
            if (e.Parent is AssignmentExpressionSyntax given && given.Right == e && given.IsKind(SyntaxKind.SimpleAssignmentExpression) && NumberedTag(given.Left))
                return TagValue(e);
            if (!(e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax) || tagNumbers.Contains(e)
                || e.Parent is MemberAccessExpressionSyntax of && of.Name == e
                || e.Parent is AssignmentExpressionSyntax assigned && assigned.Left == e
                || !NumberedTag(e))
                return null;
            return TagNameFunction + "(" + TagNumber(e) + ")";
        }

        // `enemyTag == "Boss"`, `enemyTag != other.enemyTag`: a field kept as a number compared with a tag by name or
        // with another such field compares the numbers (Lowerer.Expressions.cs, `Equality`). Null for anything else,
        // which reads the field as text.
        string TagFieldCompared(BinaryExpressionSyntax b)
        {
            if (numberedTags.Count == 0)
                return null;
            ExpressionSyntax left = Strip(b.Left), right = Strip(b.Right);
            bool l = NumberedTag(left), r = NumberedTag(right);
            if (!l && !r)
                return null;
            string op = b.IsKind(SyntaxKind.EqualsExpression) ? " == " : " != ";
            if (l && r)
                return TagNumber(left) + op + TagNumber(right);
            var constant = model.GetConstantValue(l ? right : left);
            if (!constant.HasValue || !(constant.Value == null || constant.Value is string))
                return null;
            string tag = constant.Value is string named && named.Length > 0 ? TagMember(named) : "default";
            return l ? TagNumber(left) + op + tag : tag + op + TagNumber(right);
        }

        // ---- A search by a field ----

        // The study's half: the method is handed a query of each tag a search by a field can find (Identity.Tags,
        // `TagsUsed`)
        void TagFieldSearchUsed(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var search = SearchOf(method);
            if ((search == Search.FirstTagged || search == Search.AllTagged) && call.ArgumentList.Arguments.Count == 1
                && TagFieldIn(call.ArgumentList.Arguments[0].Expression, f.Model) != null)
                foreach (var tag in scannedTags)
                    QueryOf(f, null, tag);
        }

        // `GameObject.FindGameObjectsWithTag(enemyTag)`, `.Length` of it, `FindWithTag(enemyTag)`: the search of each
        // tag, picked by the field, through a function of the lowering's. Null where the search names no field.
        string TagFieldSearch(InvocationExpressionSyntax call, IMethodSymbol method, bool first)
        {
            var named = call.ArgumentList.Arguments.Count == 1 ? call.ArgumentList.Arguments[0].Expression : null;
            if (named == null || !(TagFieldOf(named) is IFieldSymbol field))
                return null;
            var queries = scannedTags.Select(tag => QueryOf(code, null, tag)).ToList();
            // Learned as the code is written (a function nothing had called): the study settles it
            if (queries.Any(q => q.Name == null))
                Settle();
            SearchCost(call, method, first, $"the tag `{named}` holds", picked: true);
            bool counted = !first && Up(call) is MemberAccessExpressionSyntax length && length.Name.Identifier.ValueText == "Length";
            bool number = numberedTags.Contains(field);
            string kind = first ? "First" : counted ? "Count" : "All", name = kind + "OfTag" + (number ? "" : "Text");
            helpers[name] = TagSearchFunction(name, kind, number);
            if (first)
                Said(name, call.ToString());
            return name + "(" + TagNumber(named) + string.Concat(queries.Select(q => ", " + q.Name)) + ")";
        }

        // `foreach (GameObject enemy in GameObject.FindGameObjectsWithTag(enemyTag))`: a loop over the list of what the
        // search finds (Identity.Tags, `TagLoop`). False where the search names no field.
        bool TagFieldLoop(ForEachStatementSyntax loop, InvocationExpressionSyntax call, IMethodSymbol method, int depth)
        {
            if (!(TagFieldSearch(call, method, false) is string found))
                return false;
            string name = loop.Identifier.ValueText;
            if (WaitsInside(loop.Statement))
                Report(call, "PCS0917", KeptHint($"entities with the tag `{call.ArgumentList.Arguments[0].Expression}`"));
            Embedded("foreach (var " + name + " in " + found + ")", loop.Statement, depth);
            return true;
        }

        // The function a search by a field goes through: a section for each tag, which goes through its query
        string TagSearchFunction(string name, string kind, bool number)
        {
            var text = new StringBuilder();
            string tagType = number ? TagEnum : "string";
            text.Append(kind == "First" ? "// The first entity that has the tag a field holds, in the order the simulation keeps its entities: no entity where there is none\n"
                : kind == "Count" ? "// How many entities have the tag a field holds\n"
                : "// Every entity that has the tag a field holds, in the order the simulation keeps its entities: a list made where it is asked for\n");
            text.Append(kind == "First" ? "Entity " : kind == "Count" ? "int " : "List<Entity> ").Append(name).Append('(').Append(tagType).Append(" tag");
            foreach (var tag in scannedTags)
                text.Append(", query (with ").Append(TagComponent(tag)).Append(") tagged").Append(TagIdentifier(tag));
            text.Append(")\n{\n");
            text.Append(kind == "First" ? "    mut Entity found = default;\n" : kind == "Count" ? "    mut var count = 0;\n" : "    mut List<Entity> found = [];\n");
            if (number && scannedTags.Count > 0)
                text.Append("    switch (tag)\n    {\n");
            foreach (var tag in scannedTags)
            {
                string rows = "tagged" + TagIdentifier(tag), inner = number ? "            " : "        ";
                text.Append(number ? "        case " + TagEnum + "." + TagIdentifier(tag) + ":\n" : "    if (tag == " + Quote(tag) + ")\n");
                text.Append(inner).Append("foreach (var row in ").Append(rows).Append(")\n");
                if (kind == "First")
                    text.Append(inner).Append("{\n").Append(inner).Append("    found = row.entity;\n").Append(inner).Append("    break;\n").Append(inner).Append("}\n");
                else
                    text.Append(inner).Append(kind == "Count" ? "    count += 1;\n" : "    found.Add(row.entity);\n");
                if (number)
                    text.Append(inner).Append("break;\n");
            }
            if (number && scannedTags.Count > 0)
                text.Append("    }\n");
            text.Append(kind == "Count" ? "    return count;\n" : "    return found;\n").Append("}\n");
            return text.ToString();
        }

        // ---- What is declared ----

        // The enum and its names, after the tags, where the C# is a folder's; a Unity project's build writes the same
        // from every assembly's tags (unity_keys.inc)
        string TagNumberDeclarations()
        {
            if (numberedTags.Count == 0 || tags.Count == 0)
                return "";
            var text = new StringBuilder();
            text.Append("\n// A field read as a tag holds which of the tags the code names it is: a number, 0 for none\n");
            text.Append("namespace UnityEngine\n{\n    enum Tag\n    {\n");
            bool first = true;
            foreach (var tag in tags.Keys)
            {
                text.Append("        ").Append(TagIdentifier(tag)).Append(first ? " = 1,\n" : ",\n");
                first = false;
            }
            text.Append("    }\n\n    // Its name, read as text: \"\" for none\n    string TagName(Tag tag)\n    {\n        switch (tag)\n        {\n");
            foreach (var tag in tags.Keys)
                text.Append("            case Tag.").Append(TagIdentifier(tag)).Append(": return ").Append(Quote(tag)).Append(";\n");
            text.Append("        }\n        return \"\";\n    }\n}\n");
            return text.ToString();
        }

        // The line to write where the code gives a field read as a tag text nobody can know (`enemyTag = input.text;`):
        // a pick among tags by name, each of which the field can hold (Identity.TagFields, the refusal's words). Nothing
        // for another form.
        static string TagFieldPicked(SyntaxNode at, TagField tagField)
        {
            if (!(at is AssignmentExpressionSyntax a) || !a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return null;
            var known = TagsOf(tagField).ToList();
            string one = known.Count > 0 ? known[0] : "Enemy", other = known.Count > 1 ? known[1] : one == "Boss" ? "Enemy" : "Boss";
            return $"{a.Left} = {a.Right} == {Quote(other)} ? {Quote(other)} : {Quote(one)};";
        }

        // What the facts file says of a field read as a tag besides (Identity.TagFields, `TagFieldFacts`): whether it is
        // kept as a number, and the tags a search by it goes through, which the build holds the Inspector's values to
        string TagFieldFactsMore(IFieldSymbol field) =>
            (numberedTags.Contains(field) ? ", \"number\": true" : "")
            + (searchedTagFields.Contains(field) ? ", \"searched\": [" + string.Join(", ", scannedTags.Select(Json)) + "]" : "");

        // ...and of it among its class's fields: kept as a number, it is no text the running game can hand plain C#,
        // so Unity's side leaves it the object's own value and says so where plain C# reads it (the package's
        // IdentityWeaver, `Lacks`), the class's other fields shown as before
        string TagFieldShown(ISymbol member) => member is IFieldSymbol field && numberedTags.Contains(field) ? ", \"tag\": true" : "";
    }
}
