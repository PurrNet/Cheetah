// Unity's objects found by their names: `transform.Find("Muzzle")`, `transform.Find("Body/Turret")`,
// `GameObject.Find("DropOff")`, `GameObject.Find("/Base/Pad")`. The names the code finds by are known when it is
// compiled (constants), and an object's name when its scene or prefab is baked, so nothing of a name is kept for an
// object no code asks by name: each name the code finds by is a component with nothing in it,
// UnityEngine.Names.<Name>, which the bake gives the entities whose objects have that name, and the facts list the
// paths the code finds by, so that the bake makes the objects on them entities and no other (compiler/cli/unity_names.inc).
//
// `transform.Find` goes through the transform's children for the first that has the name's component, and through
// that one's for the next name of a path: it costs the children it goes through, as Unity's does. `GameObject.Find`
// is a search, as `FindWithTag` is (Identity.Tags): the first entity that is on and has the last name's component, in
// the order the simulation keeps its entities, whose objects above have the path's other names.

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
        const string NameSpace = "UnityEngine.Names";

        // A path the code finds objects by: its names, and whether it is `GameObject.Find`'s (from anywhere in the
        // scene, or from its top where it starts with `/`) or `transform.Find`'s (down from a transform)
        sealed class FoundPath
        {
            public string[] Parts;
            public bool Scene, Rooted;
        }

        // Each name the code finds by, and each path, by its text and kind
        readonly SortedSet<string> foundNames = new SortedSet<string>(StringComparer.Ordinal);
        readonly SortedDictionary<string, FoundPath> foundPaths = new SortedDictionary<string, FoundPath>(StringComparer.Ordinal);

        // The classes whose code finds by name under their own object, and whether any code finds under another's
        readonly HashSet<INamedTypeSymbol> findsOwn = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
        bool findsAny;

        string NameComponent(string name)
        {
            foundNames.Add(name);
            return NameSpace + "." + TagIdentifier(name);
        }

        void PathFound(string[] parts, bool scene, bool rooted)
        {
            foreach (var part in parts)
                NameComponent(part);
            foundPaths[(scene ? (rooted ? "/" : "?") : ".") + string.Join("/", parts)] = new FoundPath { Parts = parts, Scene = scene, Rooted = rooted };
        }

        // The names of the path a find is handed, where the code names it as a constant: refused (null) where it
        // doesn't, or where a name of it is empty. `/` first is `GameObject.Find`'s, from the scene's top.
        string[] PathOf(ExpressionSyntax e, bool scene, out bool rooted)
        {
            rooted = false;
            string what = scene ? "GameObject.Find" : "transform.Find";
            var value = model.GetConstantValue(e);
            if (!value.HasValue || !(value.Value is string text))
            {
                string local = model.GetSymbolInfo(Strip(e)).Symbol is ISymbol named && (named is IFieldSymbol || named is IPropertySymbol || named is ILocalSymbol || named is IParameterSymbol) ? named.Name : "muzzleName";
                RefuseAt(e, "PCS0509", $"`{e}` must be a constant name in simulated code. Write the name, `{what}(\"Muzzle\")`, or use `const string {local} = \"Muzzle\";`. For an object set in the Inspector, use a field: `public Transform muzzle;`.");
                return null;
            }
            string shown = Json(text);
            if (text.StartsWith("/", StringComparison.Ordinal))
            {
                if (!scene)
                {
                    RefuseAt(e, "PCS0509", $"`transform.Find` searches below this transform, so {shown} can't start with `/`. Use `transform.Find(\"Body/Turret\")`, or `GameObject.Find(\"/Base/Pad\")` to search from the top of the scene.");
                    return null;
                }
                rooted = true;
                text = text.Substring(1);
            }
            if (text.Length == 0)
            {
                RefuseAt(e, "PCS0509", $"{shown} is empty. Write the object's name: `{what}(\"Muzzle\")`.");
                return null;
            }
            var parts = text.Split('/');
            if (parts.Any(part => part.Length == 0))
            {
                RefuseAt(e, "PCS0509", $"{shown} has an empty name in its path. Write an object's name between each `/`: `{what}(\"Body/Turret\")`.");
                return null;
            }
            return parts;
        }

        // The last name of a path the code names as a constant, which a `GameObject.Find` search goes through the
        // entities of (Identity.Tags, SearchQuery); null where it is refused.
        static string LastNameOf(InvocationExpressionSyntax call, CachedModel m)
        {
            if (call.ArgumentList.Arguments.Count != 1 || !(m.GetConstantValue(call.ArgumentList.Arguments[0].Expression) is var value) || !value.HasValue
                || !(value.Value is string text))
                return null;
            var parts = (text.StartsWith("/", StringComparison.Ordinal) ? text.Substring(1) : text).Split('/');
            return parts.Any(part => part.Length == 0) ? null : parts[parts.Length - 1];
        }

        // What the facts take of a find: the World, where `GameObject.Find`'s path goes up from what it finds
        // (Identity.Tags, TagsUsed). `transform.Find` is a Transform member under the entity's (Identity.Facts).
        void FindsUsed(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (SearchOf(method) != Search.ByName || call.ArgumentList.Arguments.Count != 1)
                return;
            var value = f.Model.GetConstantValue(call.ArgumentList.Arguments[0].Expression);
            if (value.HasValue && value.Value is string text && (text.StartsWith("/", StringComparison.Ordinal) || text.IndexOf('/') >= 0))
                Asks(f, Access.Read);
        }

        // Noted where the code is written: the object a `transform.Find` goes down from, the code's own or any
        void NoteFind(ExpressionSyntax transform)
        {
            if (code == null)
                return;
            if ((transform == null || IsSelfTransform(Strip(transform), code)) && code.Identity != null)
                findsOwn.Add(code.Identity);
            else
                findsAny = true;
        }

        // `t.Find("Muzzle")`, `t.Find("Body/Turret")`: the child of that name, and its child of the next name. Its
        // one argument is checked by ChildCall.
        string ChildFound(InvocationExpressionSyntax call, ExpressionSyntax receiver)
        {
            var parts = PathOf(call.ArgumentList.Arguments[0].Expression, false, out _);
            if (parts == null)
                return "default";
            NoteFind(receiver);
            PathFound(parts, false, false);
            string world = TheWorld(call), found = AboveOf(call, receiver);
            // (Unity's gives null where a part before the last is missing, as where the last is)
            for (int i = 0; i < parts.Length; i++)
                found = ChildNamed(parts[i]) + "(" + world + ", " + (i > 0 ? "Maybe(" + found + ")" : found) + ")";
            return found;
        }

        string ChildNamed(string name)
        {
            string helper = "UnityChildNamed" + TagIdentifier(name);
            return Use(helper, said: $".transform.Find({Json(name)})", code:
                CommentOf($"Unity's transform.Find({Json(name)}) of one name: the first of `parent`'s children whose object has the name, on or off, in the hierarchy's order; no entity where there is none.") +
                "Entity " + helper + "(World world, Entity parent)\n" +
                "{\n" +
                "    for (var child = world.FirstChild(parent); child != default; child = world.NextSibling(child))\n" +
                "    {\n" +
                "        if (world.Has<" + NameComponent(name) + ">(child))\n" +
                "            return child;\n" +
                "    }\n" +
                "    return default;\n" +
                "}\n");
        }

        // `GameObject.Find("DropOff")`, `GameObject.Find("Base/Pad")`, `GameObject.Find("/Base")`: the first entity
        // that is on and has the last name, whose objects above have the others, the first of them at the scene's top
        // where the path starts with `/` (nothing above it but the scene, which has no Transform).
        string NamedSearch(InvocationExpressionSyntax call)
        {
            if (code == null)
                return RefuseAt(call, "PCS0521", "`GameObject.Find` only works in a method, not in a property, an operator or a constant. Move the search into a method.");
            var parts = PathOf(call.ArgumentList.Arguments[0].Expression, true, out bool rooted);
            if (parts == null)
                return "default";
            PathFound(parts, true, rooted);
            var query = QueryOf(code, null, parts[parts.Length - 1], named: true);
            // Learned as the code is written (a function nothing had called): the study settles it
            if (query.Name == null)
                Settle();
            string text = (rooted ? "/" : "") + string.Join("/", parts), helper = "UnityFindNamed" + TagIdentifier(text);
            bool walks = rooted || parts.Length > 1;
            var body = new StringBuilder();
            body.Append(CommentOf($"Unity's GameObject.Find({Json(text)}): the first entity that is on and whose object is named {Json(parts[parts.Length - 1])}" +
                (parts.Length > 1 ? ", under objects named " + string.Join(" and ", parts.Take(parts.Length - 1).Reverse().Select(Json)) + " in turn" : "") +
                (rooted ? ", the last at the top of its scene" : "") + ", in the order the simulation keeps its entities; no entity where there is none."));
            body.Append("Entity ").Append(helper).Append('(').Append(walks ? "World world, " : "").Append("query (with ").Append(QueryComponent(query)).Append(") rows)\n{\n");
            body.Append("    mut Entity found = default;\n    foreach (var row in rows)\n    {\n");
            if (walks)
            {
                body.Append("        ").Append(parts.Length > 1 ? "mut " : "").Append("var at = row.entity;\n");
                for (int i = parts.Length - 2; i >= 0; i--)
                {
                    body.Append("        at = world.Parent(at);\n");
                    body.Append("        if (!world.Has<").Append(NameComponent(parts[i])).Append(">(at))\n            continue;\n");
                }
                // At the top of its scene: under nothing, or under the scene's own entity, which is no object and has
                // SceneTop (the bake's). Not a test of whether the one above has a Transform, which would keep every
                // Transform of the match for this read of an entity that can be any
                if (rooted)
                    body.Append("        var above = world.Parent(at);\n        if (above != default && !world.Has<UnityEngine.SceneTop>(above))\n            continue;\n");
            }
            body.Append("        found = row.entity;\n        break;\n    }\n    return found;\n}\n");
            Use(helper, body.ToString(), $"GameObject.Find({Json(text)})");
            return helper + "(" + (walks ? TheWorld(call) + ", " : "") + query.Name + ")";
        }

        // ---- What is declared, and what the facts say ----

        // The names' components, as text: the game's own where the C# is a folder's, and the build's in a Unity
        // project, which writes the same from every assembly's facts.
        string NameDeclarations()
        {
            if (foundNames.Count == 0)
                return "";
            var text = new StringBuilder();
            text.Append("\n// The names the code finds Unity's objects by: an entity has a name's component where its object has the name\n");
            text.Append("namespace ").Append(NameSpace).Append("\n{\n");
            foreach (var name in foundNames)
                text.Append("    component ").Append(TagIdentifier(name)).Append(" { }\n");
            text.Append("}\n");
            if (foundPaths.Values.Any(p => p.Rooted))
                text.Append("\n// A scene's own entity, which is no object: the objects under it are at the top of the scene\n")
                    .Append("namespace UnityEngine\n{\n    component SceneTop { }\n}\n");
            return text.ToString();
        }

        // An identity's: its code finds by name under its own object (Identity.cs, beside `children`)
        string FindsKey(INamedTypeSymbol identity) => findsOwn.Contains(identity) ? "      \"finds\": true,\n" : "";

        // The assembly's: whether its code asks what is above an object, where a scene's own entity is none
        // (Identity.Hierarchy), each name and its component's, each path, and whether its code finds under any object
        string NameFacts()
        {
            var json = new StringBuilder(AsksSceneTop ? ",\n  \"sceneTop\": true" : "");
            if (foundNames.Count == 0)
                return json.ToString();
            json.Append(",\n  \"names\": [");
            json.Append(string.Join(",", foundNames.Select(n => "\n    { \"name\": " + Json(n) + ", \"id\": " + Json(TagIdentifier(n)) + " }")));
            json.Append("\n  ],\n  \"paths\": [");
            json.Append(string.Join(",", foundPaths.Values.Select(p => "\n    { \"path\": [" + string.Join(", ", p.Parts.Select(Json)) + "]"
                + (p.Scene ? ", \"scene\": true" : "") + (p.Rooted ? ", \"rooted\": true" : "") + " }")));
            json.Append("\n  ]");
            if (findsAny)
                json.Append(",\n  \"findsOfAny\": true");
            return json.ToString();
        }

        // ---- The order of an entity among its siblings ----

        // `t.GetSiblingIndex()`: the entity's place among the children of the one above it, as `GetChild` counts them
        string SiblingIndex(InvocationExpressionSyntax call, ExpressionSyntax receiver)
        {
            NoteAsked(siblingsAsked, receiver);
            return Use("UnitySiblingIndex",
                "// Unity's transform.GetSiblingIndex(): the entity's place among the children of the entity above it, the first\n" +
                "// given its parent first (a scene's top objects among the scene's); 0 where nothing is above it.\n" +
                "int UnitySiblingIndex(World world, Entity entity)\n" +
                "{\n" +
                "    mut var index = 0;\n" +
                "    for (var at = world.FirstChild(world.Parent(entity)); at != default && at != entity; at = world.NextSibling(at))\n" +
                "        index++;\n" +
                "    return index;\n" +
                "}\n") + "(" + TheWorld(call) + ", " + AboveOf(call, receiver) + ")";
        }

        // The call of such a statement; null for any other (an embedded one is written as a block of its own:
        // Lowerer.Statements.cs, Embedded)
        InvocationExpressionSyntax LastSiblingCall(StatementSyntax s) => s is ExpressionStatementSyntax said ? LastSiblingCall(said.Expression) : null;

        InvocationExpressionSyntax LastSiblingCall(ExpressionSyntax e) =>
            code != null && e is InvocationExpressionSyntax call
            && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && method.Name == "SetAsLastSibling" && IsTransformType(method.ContainingType) ? call : null;

        // ...and a method's arrow body, `void Last() => transform.SetAsLastSibling();` (Lowerer.Code.cs, ExpressionBody)
        bool LastSiblingBody(ExpressionSyntax e, int depth) => LastSiblingCall(e) is InvocationExpressionSyntax call && LastSiblingLines(call, false, depth);

        // `transform.SetAsLastSibling();`: the entity given no parent and then its parent again, its local place kept, so
        // that it goes after the others, as a child given a parent does; both at the end of the tick, as every parent
        // given. Written as the statements it is, with the parent read first. False for any other statement.
        bool LastSiblingStatement(StatementSyntax s, int depth)
        {
            return LastSiblingCall(s) is InvocationExpressionSyntax call
                && LastSiblingLines(call, !(s.Parent is BlockSyntax || s.Parent is SwitchSectionSyntax || s.Parent is GlobalStatementSyntax), depth);
        }

        // Its lines, a block of their own where the statement is `alone` (an `if`'s with no braces)
        bool LastSiblingLines(InvocationExpressionSyntax call, bool alone, int depth)
        {
            var receiver = ReceiverOf(call);
            string child = ChildOf(call, receiver), above = ChainName("above", call);
            int inner = alone ? depth + 1 : depth;
            if (alone)
                Line(depth, "{");
            // An entity a call gives (`transform.Find("Spare")`) is kept in a local, found once
            if (!System.Text.RegularExpressions.Regex.IsMatch(child, @"^[A-Za-z_][A-Za-z_0-9.]*$"))
            {
                string moved = ChainName("moved", call);
                Line(inner, "var " + moved + " = " + child + ";");
                child = moved;
            }
            // (of no object, the line below says it: what it changes is what the C# asked for)
            Line(inner, "var " + above + " = " + TheWorld(call) + ".Parent(Maybe(" + child + "));");
            Line(inner, child + ".SetParent(default, false);");
            Line(inner, child + ".SetParent(Maybe(" + above + "), false);");
            if (alone)
                Line(depth, "}");
            return true;
        }
    }
}
