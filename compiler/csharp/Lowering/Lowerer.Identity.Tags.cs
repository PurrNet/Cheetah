// Unity's tags and its searches of the scene, in the simulation's code
//
// A tag the code names is a component with no fields, UnityEngine.Tags.<Tag>: `x.CompareTag("Enemy")` and
// `x.tag == "Enemy"` ask whether the entity has it, `x.tag = "Dead"` takes every other tag off the entity and puts
// that one on (UnityEngine.SetTag.Dead), and the build gives the component to every object Unity has under the tag.
// The tag has to be known when the code is compiled, as a component is.
//
// A search is a query. `FindObjectsOfType<T>()` (and `FindObjectsByType<T>`) looped over is the loop `FindAll<T>()`
// is; `GameObject.FindGameObjectsWithTag("Enemy")` looped over goes through the entities that have the tag's
// component; either kept as a value is a list of entities made where it is asked for. The ones that give one object
// (`FindObjectOfType<T>()`, `FindFirstObjectByType<T>()`, `FindAnyObjectByType<T>()`, `FindWithTag`,
// `FindGameObjectWithTag`) give the first row: the first in the order the simulation keeps its entities, which is the
// same on every machine and is not the order Unity would find them in.
//
// The declarations (the tags' components, a function for each tag the code sets) are written with the game's text
// where the C# is a folder's; in a Unity project they are the build's to write, once for every assembly, from what
// each assembly's facts file names (compiler/cli/unity_assets.c).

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
        const string TagSpace = "UnityEngine.Tags", TagSetSpace = "UnityEngine.SetTag";

        // How the component of a tag the code gives an object is kept: in the entity's row, with a mark for whether
        // the entity has it. A tag is given to whatever entity the code is handed, so one kept as any other component
        // is (its entities in rows of their own) would double the combinations of components the game is compiled
        // for, for every such tag: 5 kinds of entity and 7 tags set were 768 archetypes and 14.7 MB of C where this
        // is 6 and 0.3 MB. A tag the code only asks about is
        // given by the build to the objects Unity has under it, and stays a component as any other: a search by it
        // goes straight to the entities that have it.
        // [TickEnd]: the tag an object is given and those it loses for it turn together, for the code that gives it too.
        const string SetTagKept = "[Sparse, TickEnd] ";

        // Each tag the simulation's code names, and whether any of it sets the tag
        readonly SortedDictionary<string, bool> tags = new SortedDictionary<string, bool>(StringComparer.Ordinal);

        // A tag's name as an identifier, a different one for every tag whatever the others are (two assemblies name
        // one tag alike): a letter or a digit of ASCII is itself, `_` is `__`, and anything else is `_` and the
        // character's number in four hex digits ("Player 1" is Player_00201). A first character that is a digit, or
        // that makes the whole a word of the language's, is written by its number too.
        static string TagIdentifier(string tag)
        {
            var name = new StringBuilder();
            for (int i = 0; i < tag.Length; i++)
            {
                char c = tag[i];
                bool digit = c >= '0' && c <= '9', letter = c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z';
                if (letter && !(i == 0 && (IsLanguages(tag) || PurrWords.Leading.Contains(tag))) || digit && i > 0)
                    name.Append(c);
                else if (c == '_')
                    name.Append("__");
                else
                    name.Append('_').Append(((int)c).ToString("x4", CultureInfo.InvariantCulture));
            }
            return name.ToString();
        }

        string TagComponent(string tag, bool set = false)
        {
            tags[tag] = tags.TryGetValue(tag, out var known) && known || set;
            return TagSpace + "." + TagIdentifier(tag);
        }

        static bool OnAnObject(ISymbol member) =>
            member != null && IsUnity(member.ContainingType) && (member.ContainingType.Name == "Component" || member.ContainingType.Name == "GameObject");

        static bool IsTagProperty(ISymbol symbol) => symbol is IPropertySymbol && symbol.Name == "tag" && OnAnObject(symbol);

        static bool IsCompareTag(IMethodSymbol method) => method != null && method.Name == "CompareTag" && OnAnObject(method);

        // The tag an expression names where that is known when the code is compiled; null where it isn't.
        static string TagConstant(ExpressionSyntax e, CachedModel m)
        {
            var value = m.GetConstantValue(e);
            return value.HasValue && value.Value is string tag && tag.Length > 0 ? tag : null;
        }

        string TagOf(ExpressionSyntax e)
        {
            if (TagConstant(e, model) is string tag)
                return tag;
            if (model.GetConstantValue(e) is var empty && empty.HasValue && empty.Value is string)
            {
                RefuseAt(e, "PCS0538", "An empty tag matches nothing. For an object with no tag, use `CompareTag(\"Untagged\")`.");
                return null;
            }
            string name = model.GetSymbolInfo(Strip(e)).Symbol is ISymbol named && (named is IFieldSymbol || named is IPropertySymbol || named is ILocalSymbol || named is IParameterSymbol) ? named.Name : "enemyTag";
            RefuseAt(e, "PCS0538", $"`{e}` must be a constant tag. Write `CompareTag(\"Enemy\")`, or use `const string {name} = \"Enemy\";`. To choose a tag in the Inspector, keep an enum field and test each tag by name.");
            return null;
        }

        // `x.CompareTag("Enemy")`: whether the entity has the tag's component. Null for any other call.
        string TagCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsCompareTag((method.ReducedFrom ?? method).OriginalDefinition) || call.ArgumentList.Arguments.Count != 1)
                return null;
            return TagTest(call, ReceiverOf(call), call.ArgumentList.Arguments[0].Expression, true);
        }

        // `x.tag == "Enemy"`, `"Enemy" != tag`: the same test. Null for any other comparison.
        string TagCompared(BinaryExpressionSyntax b)
        {
            ExpressionSyntax left = Strip(b.Left), right = Strip(b.Right);
            bool leftTag = IsTagProperty(model.GetSymbolInfo(left).Symbol), rightTag = IsTagProperty(model.GetSymbolInfo(right).Symbol);
            if (!leftTag && !rightTag)
                return null;
            if (leftTag && rightTag)
                return RefuseAt(b, "PCS0538", $"Simulated code can't compare the tags of two objects. Check each one by name: `{ReceiverText(left)}CompareTag(\"Enemy\") && {ReceiverText(right)}CompareTag(\"Enemy\")`.");
            return TagTest(b, ReceiverOf(leftTag ? left : right), leftTag ? b.Right : b.Left, b.IsKind(SyntaxKind.EqualsExpression));
        }

        static string ReceiverText(ExpressionSyntax tag) => ReceiverOf(tag) is ExpressionSyntax of ? of + "." : "";

        string TagTest(SyntaxNode at, ExpressionSyntax receiver, ExpressionSyntax named, bool has)
        {
            if (code == null)
                return RefuseAt(at, "PCS0521", "Tags can only be checked in a method. Move this into one, out of the property, operator or constant.");
            if (TagFieldOf(named) is IFieldSymbol tagField)
                return TagFieldAsked(at, receiver, named, tagField, has);
            var tag = TagOf(named);
            if (tag == null)
                return "false";
            return (has ? "" : "!") + code.WorldName + ".Has<" + TagComponent(tag) + ">(" + On(receiver) + ")";
        }

        // `x.tag = "Dead"`: every other tag the code names is taken off the entity and this one put on, at the end of
        // the tick, as a component is added. Null for any other assignment.
        string TagAssigned(AssignmentExpressionSyntax a)
        {
            var target = Strip(a.Left);
            if (!IsTagProperty(model.GetSymbolInfo(target).Symbol))
                return null;
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) || !(a.Parent is ExpressionStatementSyntax || a.Parent is ArrowExpressionClauseSyntax || IsChainLine(a)))
                return RefuseAt(a, "PCS0538", "Set a tag in its own statement: `tag = \"Dead\";`.");
            if (code == null)
                return RefuseAt(a, "PCS0521", "Tags can only be set in a method. Move this into one, out of the property, operator or constant.");
            var given = ChainEnd(a.Right); // `tag = other.tag = "Dead";` (Lowerer.Forms.Chained.cs)
            if (TagFieldOf(given) is IFieldSymbol tagField)
                return TagFieldSet(a, ReceiverOf(target), given, tagField);
            var tag = TagOf(given);
            if (tag == null)
                return "default";
            TagComponent(tag, set: true);
            return TagSetSpace + "." + TagIdentifier(tag) + "(" + On(ReceiverOf(target)) + ")";
        }

        // `tag` anywhere else: its name as text, which the simulation doesn't keep.
        string TagRead(SyntaxNode at, ExpressionSyntax receiver) =>
            RefuseAt(at, "PCS0538", $"Simulated code can't read `tag` as text. Check for a tag by name: `{(receiver == null ? "" : receiver + ".")}CompareTag(\"Enemy\")` or `{(receiver == null ? "" : receiver + ".")}tag == \"Enemy\"`. Replace a `switch` with an `if` for each tag.");

        // ---- Searches ----

        enum Search { None, First, All, FirstTagged, AllTagged, ByName }

        static readonly HashSet<string> SearchWords = new HashSet<string>(StringComparer.Ordinal)
        {
            "FindObjectOfType", "FindFirstObjectByType", "FindAnyObjectByType", "FindObjectsOfType", "FindObjectsByType",
            "FindWithTag", "FindGameObjectWithTag", "FindGameObjectsWithTag", "Find",
        };

        static Search SearchOf(IMethodSymbol method)
        {
            if (method == null)
                return Search.None;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            var owner = method.ContainingType;
            if (!IsUnity(owner) || owner.Name != "Object" && owner.Name != "GameObject")
                return Search.None;
            switch (method.Name)
            {
                case "FindObjectOfType": case "FindFirstObjectByType": case "FindAnyObjectByType":
                    return method.TypeParameters.Length == 1 ? Search.First : Search.None;
                case "FindObjectsOfType": case "FindObjectsByType":
                    return method.TypeParameters.Length == 1 ? Search.All : Search.None;
                case "FindWithTag": case "FindGameObjectWithTag":
                    return Search.FirstTagged;
                case "FindGameObjectsWithTag":
                    return Search.AllTagged;
                case "Find":
                    return owner.Name == "GameObject" ? Search.ByName : Search.None;
            }
            return Search.None;
        }

        static bool SameQuery(FoundQuery a, FoundQuery b) => (a.Tag == null ? b.Tag == null && Same(a.Type, b.Type) : a.Tag == b.Tag && a.Named == b.Named) && a.Inactive == b.Inactive && a.Owned == b.Owned;

        // The query of a method for the entities that have an identity, or a tag's component: the one it has, or a new one.
        // (`inactive`: it finds the objects that are off too, Identity.Active; `named`: `tag` is a name's, Identity.Names)
        static FoundQuery QueryOf(Facts f, INamedTypeSymbol type, string tag, bool inactive = false, bool named = false, bool owned = false)
        {
            var query = f.Queries.FirstOrDefault(q => (tag == null ? q.Tag == null && Same(q.Type, type) : q.Tag == tag && q.Named == named) && q.Inactive == inactive && q.Owned == owned);
            if (query == null)
                f.Queries.Add(query = new FoundQuery { Type = type, Tag = tag, Inactive = inactive, Named = named, Owned = owned });
            return query;
        }

        string QueryComponent(FoundQuery query) => query.Tag != null ? (query.Named ? NameComponent(query.Tag) : TagComponent(query.Tag)) : ComponentName(query.Type);

        static string QueryLabel(FoundQuery query) => (query.Tag != null ? (query.Named ? "Named" : "Tagged") + TagIdentifier(query.Tag) : (query.Owned ? "Owned" : "") + PhysicsName(query.Type)) + InactiveLabel(query);

        // The query a search goes through, where it names an identity or a tag known when the code is compiled.
        FoundQuery SearchQuery(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            switch (SearchOf(method))
            {
                case Search.First:
                case Search.All:
                    return method.TypeArguments[0] is INamedTypeSymbol type && (IsIdentity(type) && !type.IsAbstract || IsBodySearch(method)) ? QueryOf(f, type, null, FindsInactive(call, f.Model)) : null;
                case Search.FirstTagged:
                case Search.AllTagged:
                    return call.ArgumentList.Arguments.Count == 1 && TagConstant(call.ArgumentList.Arguments[0].Expression, f.Model) is string tag ? QueryOf(f, null, tag) : null;
                case Search.ByName:
                    return LastNameOf(call, f.Model) is string name ? QueryOf(f, null, name, named: true) : null; // (Identity.Names)
            }
            return null;
        }

        static bool IsLoopSource(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent is ForEachStatementSyntax loop && loop.Expression == at;
        }

        // What a method's code asks about tags and of searches: the World for a tag asked, its entity for a tag set,
        // and a query for each search (a loop over an identity's entities has the same one, from its own study).
        void TagsUsed(Facts f)
        {
            foreach (var node in Seen(f))
            {
                switch (node)
                {
                    case InvocationExpressionSyntax call when f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                        if (IsCompareTag((method.ReducedFrom ?? method).OriginalDefinition))
                            Asks(f, Access.Read);
                        else if (SearchOf(method) != Search.None)
                        {
                            SearchQuery(f, call, method);
                            TagFieldSearchUsed(f, call, method); // A search by a field's tag (Identity.TagSearch)
                            FindsUsed(f, call, method); // (Identity.Names)
                        }
                        break;
                    case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression))
                        && (IsTagProperty(f.Model.GetSymbolInfo(Strip(b.Left)).Symbol) || IsTagProperty(f.Model.GetSymbolInfo(Strip(b.Right)).Symbol)):
                        Asks(f, Access.Read);
                        break;
                    case AssignmentExpressionSyntax a when IsTagProperty(f.Model.GetSymbolInfo(Strip(a.Left)).Symbol):
                        f.Entity |= HasOwn(f);
                        f.Alters = true;
                        break;
                }
            }
        }

        // ---- A search a statement keeps, written as the loop it is ----
        //
        // `Enemy any = FindObjectOfType<Enemy>();` and `total = GameObject.FindGameObjectsWithTag("Enemy").Length;`
        // are the loop a person writes, in the method itself, and their value a local the statement then reads. A
        // loop written in a system that runs once a tick is one the schedule may run across threads;
        // one inside a function the system calls never is, so a search through a
        // function (below, where a search is part of a larger expression) goes in order whatever its size.

        // The local each such search's value is in, and the statements being written with theirs
        readonly Dictionary<SyntaxNode, string> searched = new Dictionary<SyntaxNode, string>();
        readonly HashSet<SyntaxNode> searching = new HashSet<SyntaxNode>();

        // The search a statement keeps or assigns whole, or its count: null for any other statement.
        InvocationExpressionSyntax SearchKept(StatementSyntax s, out bool counted)
        {
            counted = false;
            if (code == null)
                return null;
            ExpressionSyntax value = null;
            if (s is LocalDeclarationStatementSyntax local && local.Declaration.Variables.Count == 1)
                value = local.Declaration.Variables[0].Initializer?.Value;
            else if (s is ExpressionStatementSyntax said && said.Expression is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                value = a.Right;
            if (value == null)
                return null;
            value = Strip(value);
            if (value is MemberAccessExpressionSyntax m && m.Name.Identifier.ValueText == "Length")
            {
                counted = true;
                value = Strip(m.Expression);
            }
            if (!(value is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            var search = SearchOf(method);
            bool one = search == Search.First || search == Search.FirstTagged, every = search == Search.All || search == Search.AllTagged;
            // One that names no class of the simulation's or no tag known here is refused where its value is written; a
            // search for the Rigidbodies is its function's, which leaves scenery out (Unity.Physics.Kept, IsBodySearch)
            return (counted ? every : one) && !IsBodySearch(method) && SearchQuery(code, call, method) != null ? call : null;
        }

        // A name for a local the lowering makes at `at`: none of the code's, and none made for the method already.
        string SearchName(SyntaxNode at, string wanted)
        {
            var member = at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().First();
            var made = new HashSet<string>(searched.Where(k => k.Key.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().First() == member).Select(k => k.Value));
            string name = FreshName(at, wanted);
            for (int n = 2; made.Contains(name); n++)
                name = FreshName(at, wanted + n);
            // (a chain's loop in the method takes another: Lowerer.Linq.cs, `ChainName`)
            if (!chainTaken.TryGetValue(member, out var taken))
                chainTaken[member] = taken = new HashSet<string>(StringComparer.Ordinal);
            taken.Add(name);
            return name;
        }

        // Writes such a statement: the loop, then the statement with the local where the search was. False for any
        // other statement.
        bool SearchStatement(StatementSyntax s, int depth)
        {
            if (searching.Contains(s) || !(SearchKept(s, out bool counted) is InvocationExpressionSyntax call))
                return false;
            var method = (IMethodSymbol)model.GetSymbolInfo(call).Symbol;
            var query = SearchQuery(code, call, method);
            // Learned as the code is written (a function nothing had called): the study settles it
            if (query.Name == null)
                Settle();
            SearchCost(call, method, !counted, query.Tag != null ? "the tag " + query.Tag : query.Type.Name);
            // Under an `if` with no braces the lines are a block of their own
            bool alone = !(s.Parent is BlockSyntax || s.Parent is SwitchSectionSyntax || s.Parent is GlobalStatementSyntax);
            int inner = alone ? depth + 1 : depth;
            if (!searched.TryGetValue(call, out var name))
                searched[call] = name = SearchName(s, counted ? "count" : "found");
            string row = FreshName(s, "row");
            if (alone)
                Line(depth, "{");
            if (counted)
            {
                Line(inner, "mut var " + name + " = 0;");
                Line(inner, "foreach (var " + row + " in " + query.Name + ") " + name + " += 1;");
            }
            else
            {
                Line(inner, "mut " + SearchEntity(query, call) + " " + name + " = default;");
                Line(inner, "foreach (var " + row + " in " + query.Name + ")");
                Line(inner, "{");
                Line(inner + 1, name + " = " + row + ".entity;");
                Line(inner + 1, "break;");
                Line(inner, "}");
            }
            searching.Add(s);
            try
            {
                Statement(s, inner);
            }
            finally
            {
                searching.Remove(s);
            }
            if (alone)
                Line(depth, "}");
            return true;
        }

        // A search of Unity's scene where it is a value. Null for any other call.
        string SearchCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var search = SearchOf(method);
            if (search == Search.None)
                return null;
            // Its loop is written above the statement that keeps it (SearchStatement)
            if (searched.TryGetValue(call, out var kept) && call.FirstAncestorOrSelf<StatementSyntax>() is StatementSyntax keeper && searching.Contains(keeper))
                return kept;
            if (search == Search.ByName)
                return NamedSearch(call); // (Identity.Names)
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{method.Name}` only works in a method. Move the search into one, out of the property, operator or constant.");
            bool first = search == Search.First || search == Search.FirstTagged;
            FoundQuery query;
            string what;
            if (search == Search.First || search == Search.All)
            {
                var type = method.TypeArguments[0];
                if (!(type is INamedTypeSymbol identity) || (!IsIdentity(identity) || identity.IsAbstract) && !IsBodySearch(method))
                    return NotAComponent(call, type, method.Name);
                query = QueryOf(code, identity, null, FindsInactive(call, model));
                what = identity.Name;
            }
            else
            {
                // By the tag a field holds: a query of each tag it can hold, picked by the field (Identity.TagSearch)
                if (TagFieldSearch(call, method, first) is string byField)
                    return byField;
                var tag = call.ArgumentList.Arguments.Count == 1 ? TagOf(call.ArgumentList.Arguments[0].Expression) : null;
                if (tag == null)
                    return "default";
                query = QueryOf(code, null, tag);
                what = "the tag " + tag;
            }
            // Learned as the code is written (a function nothing had called): the study settles it
            if (query.Name == null)
                Settle();
            SearchCost(call, method, first, what);
            // The Rigidbodies: the rows whose body moves, scenery left out (Unity.Physics.Kept, IsBodySearch)
            if (IsBodySearch(method))
                return BodySearch(query, first, Up(call) is MemberAccessExpressionSyntax length && length.Name.Identifier.ValueText == "Length" && !first, call);
            // How many there are, with no list made to count
            if (!first && Up(call) is MemberAccessExpressionSyntax counted && counted.Name.Identifier.ValueText == "Length")
            {
                string count = "CountOf" + QueryHelper(query);
                helpers[count] = "// How many entities have " + what + "\n" +
                    $"cached int {count}(query (with {HelperComponent(query)}) rows)\n" +
                    "{\n" +
                    "    mut var count = 0;\n" +
                    "    foreach (var row in rows)\n" +
                    "        count += 1;\n" +
                    "    return count;\n" +
                    "}\n";
                return count + "(" + query.Name + ")";
            }
            string name = (first ? "FirstOf" : "AllOf") + QueryHelper(query);
            if (first)
                Said(name, call.ToString());
            string entity = HelperEntity(query);
            helpers[name] = first
                ? "// The first entity that has " + what + ", in the order the simulation keeps its entities: no entity where there is none\n" +
                    // (a `break`, not a `return` in the loop: the loop of a function a system that runs once a tick
                    // hands its query goes at once with a break, and in order with a return)
                    $"{entity} {name}(query (with {HelperComponent(query)}) rows)\n" +
                    "{\n" +
                    $"    mut {entity} found = default;\n" +
                    "    foreach (var row in rows)\n" +
                    "    {\n" +
                    "        found = row.entity;\n" +
                    "        break;\n" +
                    "    }\n" +
                    "    return found;\n" +
                    "}\n"
                : "// Every entity that has " + what + ", in the order the simulation keeps its entities: one list, kept until they change\n" +
                    $"cached List<{entity}> {name}(query (with {HelperComponent(query)}) rows)\n" +
                    "{\n" +
                    $"    mut List<{entity}> found = [];\n" +
                    "    foreach (var row in rows)\n" +
                    "        found.Add(row.entity);\n" +
                    "    return found;\n" +
                    "}\n";
            return name + "(" + query.Name + ")";
        }

        string QueryHelper(FoundQuery query) => query.Tag != null ? (query.Named ? "Named" : "Tagged") + TagIdentifier(query.Tag) : Qualified(query.Type).Replace(".", "");

        // A query's component and what it finds, as a function made for them names them: in no namespace, whatever the
        // namespace of the code that asks.
        string HelperComponent(FoundQuery query) => query.Tag != null ? QueryComponent(query) : Qualified(query.Type);
        string HelperEntity(FoundQuery query) => query.Type != null ? "Entity<" + Qualified(query.Type) + ">" : "Entity";

        // What a search finds, as its type is written: a reference that says its class where the search is by a
        // class (a row of the class's query is known to have it), and any entity where it is by a tag.
        string SearchEntity(FoundQuery query, SyntaxNode at) => query.Type != null ? TypeName(query.Type, at) : "Entity";

        // `found.Length` of a search that gives every one: the count, which the search's own call writes.
        string SearchCount(MemberAccessExpressionSyntax m)
        {
            if (code == null || m.Name.Identifier.ValueText != "Length" || !(Strip(m.Expression) is InvocationExpressionSyntax call)
                || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            var search = SearchOf(method);
            return search == Search.All || search == Search.AllTagged ? SearchCall(call, method) : null;
        }

        // `foreach (GameObject enemy in GameObject.FindGameObjectsWithTag("Enemy"))`: a loop through the entities
        // that have the tag's component, the loop's variable the row's entity.
        bool TagLoop(ForEachStatementSyntax loop, int depth)
        {
            if (code == null || !(Strip(loop.Expression) is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || SearchOf(method) != Search.AllTagged)
                return false;
            if (TagFieldLoop(loop, call, method, depth)) // By the tag a field holds (Identity.TagSearch)
                return true;
            var tag = call.ArgumentList.Arguments.Count == 1 ? TagOf(call.ArgumentList.Arguments[0].Expression) : null;
            if (tag == null)
                return true;
            var query = QueryOf(code, null, tag);
            if (query.Name == null)
                Settle();
            SearchCost(call, method, false, "the tag " + tag);
            string row = FreshName(loop, loop.Identifier.ValueText + "Row");
            // A loop that waits goes over the entities there were as it started, kept in a list: a query's rows are
            // of the tick the loop is in (Identity.Entities, `KeptLoop`)
            if (WaitsInside(loop.Statement))
            {
                string name = loop.Identifier.ValueText, list = ChainName(name + "Kept", loop);
                Report(call, "PCS0917", KeptHint("entities with the tag " + tag));
                Line(depth, "mut List<Entity> " + list + " = [];");
                Line(depth, "foreach (var " + row + " in " + query.Name + ") " + list + ".Add(" + row + ".entity);");
                Embedded("foreach (var " + name + " in " + list + ")", loop.Statement, depth);
                return true;
            }
            Line(depth, "foreach (var " + row + " in " + query.Name + ")");
            Line(depth, "{");
            Line(depth + 1, "var " + loop.Identifier.ValueText + " = " + row + ".entity;");
            if (loop.Statement is BlockSyntax block)
                Statements(block.Statements, depth + 1);
            else
                Statement(loop.Statement, depth + 1);
            Line(depth, "}");
            return true;
        }

        // A search that goes through every entity of a kind, in a method the simulation runs for each entity every
        // tick: what it costs, said once where it is written.
        // (`chained`: at the start of a chain, which goes over the entities where they are as a loop does: Lowerer.Linq.cs;
        // `picked`: by the tag a field holds, a list looped over too: Identity.TagSearch)
        void SearchCost(InvocationExpressionSyntax call, IMethodSymbol method, bool first, string what, bool chained = false, bool picked = false)
        {
            // (a method that has an identity is no static one, and a [Simulate] one is run by the simulation itself)
            if (first || !RunsAsTick(code.Method) || code.Identity == null)
                return;
            bool counted = Up(call) is MemberAccessExpressionSyntax length && length.Name.Identifier.ValueText == "Length";
            bool listed = !chained && !IsLoopSource(call) && !counted;
            string list = picked ? (counted ? "" : " It also makes a list each time.") : listed ? $" It also makes a list each time. To avoid the list, loop over the call: `foreach (var found in {call})`." : "";
            Report(call, "PCS0933", $"`{method.Name}` goes through every entity that has {what}, every tick, for each `{code.Identity.Name}`. If the result rarely changes, search once in `[On<Events.Spawned>] void OnSpawned()` and keep it in a field.{list}");
        }

        // ---- What is declared ----

        // The tags' components and the functions that set a tag, as text: the game's own where the C# is a folder's,
        // and the build's in a Unity project, which writes the same from every assembly's facts.
        string TagDeclarations()
        {
            if (tags.Count == 0)
                return "";
            var text = new StringBuilder();
            text.Append("\n// Unity's tags that the code names: an entity has a tag's component while it has the tag\n");
            text.Append("namespace ").Append(TagSpace).Append("\n{\n");
            foreach (var tag in tags)
                text.Append("    ").Append(tag.Value ? SetTagKept : "").Append("component ").Append(TagIdentifier(tag.Key)).Append(" { }\n");
            text.Append("}\n");
            if (!tags.Values.Any(set => set))
                return text.ToString();
            text.Append("\n// `tag = \"...\"`: an object has one tag, so every other is taken off the entity\n");
            text.Append("namespace ").Append(TagSetSpace).Append("\n{\n");
            bool firstOne = true;
            foreach (var tag in tags.Where(t => t.Value).Select(t => t.Key))
            {
                if (!firstOne)
                    text.Append('\n');
                firstOne = false;
                text.Append("    void ").Append(TagIdentifier(tag)).Append("(Entity entity)\n    {\n");
                foreach (var other in tags.Keys.Where(other => other != tag))
                    text.Append("        entity.Remove(").Append(TagSpace).Append('.').Append(TagIdentifier(other)).Append(");\n");
                text.Append("        entity.Add(").Append(TagSpace).Append('.').Append(TagIdentifier(tag)).Append(");\n    }\n");
            }
            text.Append("}\n");
            return text.ToString();
        }

        // The facts file's tags: each tag the code names, its component, and whether the code sets it.
        string TagFacts() =>
            // (the tags of the fields read as tags among them: Identity.TagFields, studied as the text is written)
            string.Join(",", tags.Select(t => "\n    { \"tag\": " + Json(t.Key) + ", \"component\": " + Json(TagSpace + "." + TagIdentifier(t.Key))
                + ", \"name\": " + Json(TagIdentifier(t.Key)) + (t.Value ? ", \"set\": true" : "") + " }"));
    }
}
