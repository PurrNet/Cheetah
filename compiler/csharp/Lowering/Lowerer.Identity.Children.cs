// What is under an entity, as Unity's Transform says it: `transform.childCount`, `transform.GetChild(i)`, a `foreach`
// over a `transform`, `DetachChildren()`. The simulation keeps each entity's parent, its first child and its siblings,
// and its World gives an entity's children in the order they were
// given their parent, the first given first, as Unity keeps a Transform's children: `world.ChildCount(e)`,
// `world.Child(e, i)`, `world.FirstChild(e)`, `world.NextSibling(e)`. A walk costs the entity's children, never every
// entity of the match.
//
// The Transform the children are asked of is the entity it is of, as for `transform.parent` (Identity.Hierarchy): the
// code's own, a reference's (`target.transform`), a Transform the code keeps (`waypointsRoot`), what a call gives
// (`transform.GetChild(0)`, `transform.parent`). A child is an entity, a Transform kept as a value: its members go
// through the World as a reference's do (Identity.Places, Identity.Objects). Asking costs no thread: the links change
// only as the tick ends, so purrc schedules no read of them, whoever's children they are.
//
// What is under an object is in the match where code asks for it: the facts say which classes ask what is under
// their own object (`"children": true`, an identity's) and whether code asks it of any other (`"childrenOfAny"`), and
// the bake makes every object under such an object an entity, an empty waypoint too (compiler/cli/unity_children.inc).

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Unity's Transform members that ask what is under the entity, or change it: nothing of its Transform's own
        // values, so a method that uses only these is not handed the Transform (Identity.Facts, as TransformAbove).
        static readonly HashSet<string> TransformUnder = new HashSet<string>(StringComparer.Ordinal) { "childCount", "GetChild", "DetachChildren", "GetEnumerator", "Find", "GetSiblingIndex", "SetAsLastSibling" };

        static bool IsTransformType(ITypeSymbol type) => IsEntityObject(type) && type.Name == "Transform";

        // The classes whose code asks what is under their own object, and whether any code asks it of another's
        readonly HashSet<INamedTypeSymbol> childrenOwn = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
        bool childrenAny;

        // Noted where the code is written (`code`): the Transform whose children are asked. Under the code's own
        // object are its own Transform, a child of one that is (`transform.GetChild(0)`) and a loop's child of one
        // (`foreach (Transform c in transform) c.childCount`); anything else may be any object's.
        void NoteUnder(ExpressionSyntax transform)
        {
            if (code == null)
                return;
            if (UnderOwn(transform) && code.Identity != null)
                childrenOwn.Add(code.Identity);
            else
                childrenAny = true;
        }

        bool UnderOwn(ExpressionSyntax e)
        {
            if (e == null)
                return true;
            e = Strip(e);
            if (IsSelfTransform(e, code))
                return true;
            if (e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && method.Name == "GetChild"
                && IsTransformType(method.ContainingType) && call.Expression is MemberAccessExpressionSyntax of)
                return UnderOwn(of.Expression);
            if (model.GetSymbolInfo(e).Symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.Length == 1
                && local.DeclaringSyntaxReferences[0].GetSyntax() is ForEachStatementSyntax loop && IsTransformType(model.GetTypeInfo(loop.Expression).Type))
                return UnderOwn(loop.Expression);
            return false;
        }

        // The facts' keys: an identity's (Identity.cs, beside `switchesColliders`) and the assembly's
        string ChildrenKey(INamedTypeSymbol identity) => childrenOwn.Contains(identity) ? "      \"children\": true,\n" : "";

        string ChildrenFacts() => childrenAny ? ",\n  \"childrenOfAny\": true" : "";

        // `t.childCount`
        string ChildCountValue(ExpressionSyntax m)
        {
            NoteUnder(ReceiverOf(m));
            string parent = AboveOf(m, ReceiverOf(m));
            return TheWorld(m) + ".ChildCount(" + parent + ")";
        }

        // `t.GetChild(i)`, `t.DetachChildren()`, `t.GetEnumerator()`
        string ChildCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            var arguments = call.ArgumentList.Arguments;
            if (method.Name == "GetEnumerator")
                return RefuseAt(call, "PCS0515", $"Loop over the children instead: `foreach (Transform child in {receiver?.ToString() ?? "transform"})`.");
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != method.Parameters.Length)
                return RefuseAt(call, "PCS0515", $"Pass `transform.{method.Name}`'s arguments in order, without names.");
            // A child found by its name, and the entity's place among its siblings (Identity.Names)
            if (method.Name == "Find")
                return ChildFound(call, receiver);
            if (method.Name == "GetSiblingIndex")
                return SiblingIndex(call, receiver);
            if (method.Name == "SetAsLastSibling")
                return RefuseAt(call, "PCS0528", $"Put `{call};` on its own line.");
            NoteUnder(receiver);
            string parent = AboveOf(call, receiver);
            if (method.Name == "GetChild")
            {
                // The child a loop over them holds (Identity.Children.Counted)
                if (followed.TryGetValue(call, out string held))
                    return held;
                return TheWorld(call) + ".Child(" + parent + ", " + Expression(arguments[0].Expression) + ")";
            }
            // DetachChildren: each child given no parent, its place in the world kept, as Unity's does; as every parent
            // given, when the tick ends
            if (!(call.Parent is ExpressionStatementSyntax))
                return RefuseAt(call, "PCS0528", $"Put `{call};` on its own line.");
            sceneFreesAny = true; // ...of whatever class they are (Identity.Woken)
            return UnityDetachChildren() + "(" + TheWorld(call) + ", " + parent + ")";
        }

        string UnityDetachChildren() => Use("UnityDetachChildren",
            "// Unity's transform.DetachChildren(): each child of `parent` given no parent, its place in the world kept. As\n" +
            "// every parent given, the children have none when the tick ends.\n" +
            "void UnityDetachChildren(World world, Entity parent)\n" +
            "{\n" +
            "    for (var child = world.FirstChild(parent); child != default; child = world.NextSibling(child))\n" +
            // ...and where turns go down, each on again where its own flag is (Identity.Active.Children)
            (childrenTurn ? "    {\n        child.SetParent(default);\n" + SettleHelperLine("        ", "child") + "    }\n" : "        child.SetParent(default);\n") +
            "}\n");

        // `foreach (Transform child in transform) { ... }`: the children in the hierarchy's order,
        //     for (var child = world.FirstChild(this); child != default; child = world.NextSibling(child)) { ... }
        // A body that waits goes over the children there were as the loop started, kept in a list first: after a wait
        // the links are another tick's. False where the loop isn't over a Transform.
        bool ChildrenLoop(ForEachStatementSyntax fe, int depth)
        {
            if (!IsTransformType(model.GetTypeInfo(fe.Expression).Type))
                return false;
            if (!(model.GetDeclaredSymbol(fe) is ILocalSymbol each) || !IsTransformType(each.Type))
            {
                RefuseAt(fe.Type, "PCS0515", $"Give the loop's variable a type: `foreach (Transform {fe.Identifier.ValueText} in {fe.Expression})`.");
                return true;
            }
            if (code == null)
            {
                TheWorld(fe.Expression);
                return true;
            }
            NoteUnder(fe.Expression);
            string parent = AboveOf(fe.Expression, fe.Expression), world = TheWorld(fe.Expression), name = fe.Identifier.ValueText;
            string walk(string child) => "for (var " + child + " = " + world + ".FirstChild(" + parent + "); " + child + " != default; " + child + " = " + world + ".NextSibling(" + child + "))";
            if (WaitsInside(fe.Statement))
            {
                string list = ChainName(name + "Kept", fe), child = ChainName(name + "Now", fe);
                Line(depth, "mut List<Entity> " + list + " = [];");
                Line(depth, walk(child) + " " + list + ".Add(" + child + ");");
                Embedded("foreach (var " + name + " in " + list + ")", fe.Statement, depth);
                return true;
            }
            Embedded(walk(name), fe.Statement, depth);
            return true;
        }

        // ---- GetComponentInChildren<T>(), GetComponentsInChildren<T>(), GetComponentsInParent<T>() ----

        static bool SearchesAround(IMethodSymbol method) =>
            method.Name is "GetComponentInChildren" or "GetComponentsInChildren" or "GetComponentInParent" or "GetComponentsInParent"
            && method.TypeArguments.Length == 1 && IsUnity(method.ContainingType);

        // Unity's searches of what is under an object and above it, for an identity, a body or a wheel: the object itself first,
        // then depth first in Unity's order down (each child, then what is under it, then the next child), or each parent
        // in turn up. Unity leaves out the objects that are off, unless `includeInactive` is true: an entity with
        // UnityEngine.Inactive (Identity.Active), and down, what is under it, which is off with it. Where nothing is
        // ever off, nothing is tested. `GetComponentInParent<T>()` with no argument is Identity.Entities' (InParent).
        //
        // A search costs what it goes through. It asks nothing of the bake: the entities with a T are entities
        // already, linked to the nearest entity above them, among its children in Unity's order (unity_children.inc).
        // The walk down follows a child only where the child names the entity it is under as its parent and never
        // comes back to where it started, and the walk up stops where the parents come back on themselves, so each
        // ends whatever links a world from bytes holds (Identity.Children's own loop, NextSibling, ends already).
        string ComponentsAround(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string name = method.Name;
            if (method.TypeParameters.Length != 1)
                return null;
            var type = method.TypeArguments[0];
            bool part = IsPartAsked(type); // (a collider is its entity, asked by its shapes: Unity.Physics.Colliders)
            if (!part && (!IsComponentType(type) || !IsIdentity(type) && !IsKeptBody(type)))
                return NotAComponent(call, type, name);
            if (method.Parameters.Any(p => p.Type.SpecialType != SpecialType.System_Boolean))
                return RefuseAt(call, "PCS0513", $"`{name}` can't fill a list in simulated code. Use the list it returns: `var found = {name}<{type.Name}>({(method.Parameters.Length > 1 && call.ArgumentList.Arguments.Count > 1 ? call.ArgumentList.Arguments[0].Expression.ToString() : "")});`");
            var include = call.ArgumentList.Arguments.FirstOrDefault();
            if (include != null && LeavesOff && !model.GetConstantValue(include.Expression).HasValue)
                return RefuseAt(include, "PCS0538", $"`{include.Expression}` must be a fixed value, like `true`. To choose while the game runs, test `{include.Expression}` and write one search for each.");
            if (code == null)
                return TheWorld(call);
            bool off = LeavesOff && !FindsInactive(call, model), every = name.StartsWith("GetComponents", StringComparison.Ordinal), up = name.EndsWith("Parent", StringComparison.Ordinal);
            string component = part ? type.Name : Qualified(type), reference = part ? "Entity" : "Entity<" + component + ">";
            string named(string entity) => part ? entity : reference + "(" + entity + ")";
            string helper = (every ? "All" : "First") + (up ? "Above" : "Under") + "With" + component.Replace(".", "") + (LeavesOff && !off ? "OnOrOff" : "");
            // (a body is one that moves: scenery has no Rigidbody, Unity.Physics.Kept)
            if (!every)
                Said(helper, $"{name}<{type.Name}>()");
            string has = part ? PartAt(type) : IsMovedBody(type) ? BodyOf(type) + "(world, at) != none" : $"world.Has<{component}>(at)";
            string skip = off ? "world.Has<" + InactiveComponent + ">(at)" : null, said = $"Unity's {name}<{type.Name}>({(LeavesOff && !off ? "true" : "")})";
            string left = off ? ", passing over the entities that are off" + (up ? "" : " and what is under them") : "";
            var text = new System.Text.StringBuilder();
            if (up)
            {
                text.Append(CommentOf((every
                    ? $"{said}: every entity with a {type.Name} from `from` up its parents, `from` first{left}."
                    : $"{said}: the nearest entity with a {type.Name}, from `from` up its parents{left}; none where there is none.")
                    + " A chain of parents from bytes that comes back on itself ends where the walk meets `mark` again."));
                text.Append((every ? $"List<{reference}>" : reference) + $" {helper}(World world, Entity from)\n{{\n");
                text.Append("    Entity none = default;\n");
                if (every)
                    text.Append($"    mut List<{reference}> found = [];\n");
                text.Append("    mut var at = from;\n    mut var mark = from;\n    mut var span = 1;\n    mut var walked = 0;\n");
                text.Append("    while (at != none)\n    {\n");
                text.Append($"        if ({(skip != null ? "!" + skip + " && " : "")}{has})\n");
                text.Append(every ? $"            found.Add({named("at")});\n" : $"            return {named("at")};\n");
                if (part && !IsPlatformEffector2D(type))
                    text.Append(PartsAt(type, every, skip));
                text.Append("        at = world.Parent(at);\n        walked += 1;\n");
                text.Append("        if (at == mark)\n            break;\n");
                text.Append("        if (walked == span)\n        {\n            mark = at;\n            span = span * 2;\n            walked = 0;\n        }\n");
                text.Append($"    }}\n    return {(every ? "found" : named("none"))};\n}}\n");
            }
            else
            {
                text.Append(CommentOf((every ? $"{said}: every entity with a {type.Name}" : $"{said}: the first entity with a {type.Name}")
                    + $" from `from` down, `from` first and then each child and what is under it, depth first in Unity's order{left}"
                    + (every ? "." : "; none where there is none.")
                    + " The walk goes down to a child only where it names the entity above as its parent, and never back to `from`, so it ends whatever links a world from bytes holds."));
                text.Append((every ? $"List<{reference}>" : reference) + $" {helper}(World world, Entity from)\n{{\n");
                if (!every || has.EndsWith("none", StringComparison.Ordinal))
                    text.Append("    Entity none = default;\n");
                if (every)
                    text.Append($"    mut List<{reference}> found = [];\n");
                text.Append("    mut var at = from;\n    while (at != default)\n    {\n");
                if (skip != null)
                    text.Append($"        var on = !{skip};\n");
                text.Append($"        if ({(skip != null ? "on && " : "")}{has})\n");
                text.Append(every ? $"            found.Add({named("at")});\n" : $"            return {named("at")};\n");
                text.Append($"        at = world.NextUnder(from, at, {(skip != null ? "on" : "true")});\n");
                text.Append($"    }}\n    return {(every ? "found" : named("none"))};\n}}\n");
            }
            Use(helper, text.ToString());
            return helper + "(" + TheWorld(call) + ", " + On(ReceiverOf(call)) + ")";
        }

        // A comment of the output, its words wrapped to lines of 120 at most
        static string CommentOf(string sentence)
        {
            var text = new System.Text.StringBuilder();
            var line = new System.Text.StringBuilder("//");
            foreach (var word in sentence.Split(' '))
            {
                if (line.Length > 2 && line.Length + 1 + word.Length > 120)
                {
                    text.Append(line).Append('\n');
                    line.Clear().Append("//");
                }
                line.Append(' ').Append(word);
            }
            return text.Append(line).Append('\n').ToString();
        }

        // What the facts take of a `foreach` over a Transform: the World, and the code's own entity where it is its own
        void ChildLoopFacts(Facts f, ForEachStatementSyntax loop)
        {
            if (!IsTransformType(f.Model.GetTypeInfo(loop.Expression).Type))
                return;
            if (IsSelfTransform(loop.Expression, f))
                Asks(f, Access.Read);
            else
                f.World = Max(f.World, Access.Read);
        }
    }
}
