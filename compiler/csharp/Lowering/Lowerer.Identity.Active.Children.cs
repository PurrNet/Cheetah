// Objects that are off, and what is under them: Unity's
// object turned off takes every object under it out of the scene, and turned on brings back those whose own flag is
// on; an object given a parent that is off is off, and one taken from under it is on again where its own flag is.
//
// An object's own flag is UnityEngine.InactiveSelf, which a turn adds or removes where the code runs, and whether it
// is in the scene is UnityEngine.Inactive, which follows from the flags of the object and of every object above it.
// Where objects can be under others, a turn and a change of parent send the object UnityEngine.Settle as well, whose
// handler (written once, with the components: here where the C# is a folder's, by the build in a Unity project) works
// that out for the object and everything under it, as the links and the flags are when its turn in the tick's queue
// comes: in the order the code ran its turns and its changes of parent. It tells each what it is, as a turn does
// (Enabling, Disabling), and gives it its components, depth first in Unity's order, passing over what is under an
// object off by its own flag, which is off whatever is above it: an object going on as the walk reaches it, before
// what is under it, and one going off as the walk leaves it, after what is under it, as Unity's OnEnable comes before
// its children's and its OnDisable after theirs (measured in Unity: UnityActiveTests). So a turn, off or on, writes
// the object's own flag where it runs and nothing else: the object itself is told by the handler, with what is under it.
//
// Nothing of it is written where nothing can be under anything else: a folder's C# whose simulated code asks nothing
// of the hierarchy (a parent, a child, a search of what is under or above an object, a prefab made under another
// object) lowers to the text it had. A Unity project's assemblies always have it where they turn objects off, as the
// bake puts objects under others.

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
        // What a turn and a change of parent send the object: its place in the scene is worked out again as the tick ends
        const string SettleEvent = "UnityEngine.Settle";

        // Whether turns go down to what is under the object (`ChildrenTurns`)
        bool childrenTurn;

        // The members that change what an object is under. An object put under one that is off goes off, and one taken out
        // from under it comes on, so a line of these turns objects as a SetActive does, whatever else the game turns: in a
        // Unity project, where a scene or a prefab can hold an object saved off, and in a folder's C# that turns one
        // itself, where nothing else is ever off. A new parent turns it either way, and none (`SetParent(null)`,
        // `DetachChildren`) on. What is made under a parent goes off where that is off; it alone turns no object there was,
        // so a game that only does that is one that turns none.
        static readonly string[] MovingWords = { "SetParent", "parent", "DetachChildren", "Instantiate" };

        void ParentTurns(HashSet<ISymbol> reached)
        {
            if (IsGodotHost || !switchable && !inProject)
                return;
            bool madeUnder = false;
            foreach (var tree in GameTrees(MovingWords))
            {
                var m = ModelOf(tree);
                foreach (var name in MovingWords.SelectMany(word => m.Named(word)))
                {
                    if (switchable && turnsOn && turnsOff)
                        return;
                    ExpressionSyntax at = name.Parent is MemberAccessExpressionSyntax of && of.Name == name || name.Parent is MemberBindingExpressionSyntax ? (ExpressionSyntax)name.Parent : name;
                    ExpressionSyntax given = null;
                    if (name.Identifier.ValueText == "parent")
                    {
                        if (!(at.Parent is AssignmentExpressionSyntax set) || set.Left != at)
                            continue;
                        given = set.Right;
                    }
                    else if (!(at.Parent is InvocationExpressionSyntax call) || call.Expression != at)
                        continue;
                    else if (name.Identifier.ValueText == "SetParent")
                        given = call.ArgumentList.Arguments.FirstOrDefault()?.Expression;
                    if (UnreachedMethod(name, m, reached) || !(m.GetSymbolInfo(at.Parent is InvocationExpressionSyntax asked ? asked : (ExpressionSyntax)at).Symbol is ISymbol member) || !IsUnity(member.ContainingType))
                        continue;
                    if (name.Identifier.ValueText == "Instantiate")
                    {
                        madeUnder |= member is IMethodSymbol making && making.Parameters.Any(p => p.Name == "parent");
                        continue;
                    }
                    if (member.ContainingType.Name != "Transform" || !IsEntityValue(ReceiverOf(at), m))
                        continue;
                    switchable = turnsOn = true;
                    turnsOff |= given != null && !NamesNone(given);
                }
            }
            turnsOff |= switchable && madeUnder;
        }

        // Unity's members that ask or change what is above or under an object, or make one under another: where none is
        // in the simulated code, a folder's C# has nothing under anything else
        static readonly string[] HierarchyWords = { "parent", "root", "SetParent", "IsChildOf", "childCount", "GetChild", "DetachChildren", "InChildren", "InParent", "Find", "Sibling", "foreach", "Instantiate" };

        // After `Actives`: whether the objects turned off and on can be under others. In a Unity project they can, as
        // the bake keeps Unity's hierarchy; in a folder's C#, where the simulated code reaches the hierarchy.
        void ChildrenTurns(HashSet<ISymbol> reached)
        {
            childrenTurn = switchable && (inProject || HierarchyReached(reached));
        }

        bool HierarchyReached(HashSet<ISymbol> reached)
        {
            foreach (var tree in GameTrees())
            {
                var text = tree.GetText().ToString();
                if (!HierarchyWords.Any(w => text.IndexOf(w, StringComparison.Ordinal) >= 0))
                    continue;
                var m = ModelOf(tree);
                foreach (var node in tree.AllOf<SimpleNameSyntax, ForEachStatementSyntax>())
                {
                    bool asks = node is SimpleNameSyntax name ? HierarchyMember(m.GetSymbolInfo(name).Symbol)
                        : node is ForEachStatementSyntax loop && IsTransformType(m.GetTypeInfo(loop.Expression).Type);
                    if (!asks)
                        continue;
                    var declared = node.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
                    if (declared != null && !(m.GetDeclaredSymbol(declared) is IMethodSymbol method && reached.Contains(method.OriginalDefinition)))
                        continue;
                    return true;
                }
            }
            return false;
        }

        static bool HierarchyMember(ISymbol member)
        {
            if (member == null || !(member.ContainingType is INamedTypeSymbol owner) || !IsUnity(owner))
                return false;
            if (owner.Name == "Transform" && (TransformAbove.Contains(member.Name) || TransformUnder.Contains(member.Name)))
                return true;
            if (member.Name.StartsWith("GetComponent", StringComparison.Ordinal) && (member.Name.EndsWith("InChildren", StringComparison.Ordinal) || member.Name.EndsWith("InParent", StringComparison.Ordinal)))
                return true;
            return member is IMethodSymbol making && making.Name == "Instantiate" && making.Parameters.Any(p => p.Name == "parent");
        }

        // The line after a turn, or after a change of parent, of `entity` (a name: worked out once before)
        string SettleLine(string entity)
        {
            settleSent = true;
            return entity + ".Send(" + SettleEvent + " { of = " + entity + " });";
        }

        // Whether any code sends it: code that only asks (`activeSelf`) sends none, and a handler of an event nothing
        // sends is a warning
        bool settleSent;

        bool Settles => childrenTurn && settleSent;

        // ---- A change of parent ----

        static bool IsParentSet(IMethodSymbol method) => method.Name == "SetParent" && IsUnity(method.ContainingType) && method.ContainingType.Name == "Transform";

        // `x.SetParent(p);`, `x.SetParent(p, stays);` and `x.parent = p;` of an entity, where turns go down: written as
        // they were, then the entity is sent Settle, which the queue gives it after its new parent. `transform` is the
        // Transform it is of, null for the code's own. (`x?.SetParent(p);` is written with its test: ChainedCall.)
        bool ParentMoved(ExpressionSyntax e, out ExpressionSyntax transform)
        {
            transform = null;
            if (!childrenTurn || code == null || localCode)
                return false;
            e = Strip(e);
            if (e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsParentSet(method))
            {
                transform = ReceiverOf(call);
                return transform == null || IsEntityValue(transform, model);
            }
            if (e is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(set.Left) is MemberAccessExpressionSyntax up
                && model.GetSymbolInfo(up).Symbol is IPropertySymbol property && property.Name == "parent" && IsAbove(property))
            {
                transform = up.Expression;
                return IsEntityValue(transform, model);
            }
            return false;
        }

        void ParentMovedStatement(ExpressionSyntax e, ExpressionSyntax transform, int depth)
        {
            e = Strip(e);
            string entity = AboveOf(e, transform);
            if (IsPath(entity))
            {
                var before = new List<string>();
                var line = WithAhead(e, before, () => ExpressionLine(e));
                foreach (var read in before)
                    Line(depth, read);
                if (line != null)
                    Line(depth, line);
                Line(depth, SettleLine(entity));
                return;
            }
            // An entity worked out by code (`transform.GetChild(0)`) is worked out once, into a local the change is of
            NoteTaken(transform);
            string moved = FreshLocal(e, "moved");
            code.Taken.Add(moved);
            if (e is InvocationExpressionSyntax call)
            {
                var arguments = call.ArgumentList.Arguments;
                if (arguments.Any(a => a.NameColon != null) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || arguments.Count != method.Parameters.Length)
                {
                    Line(depth, ExpressionLine(e)); // (refused, with what to write: Identity.Hierarchy)
                    return;
                }
                NoteFreed(transform, arguments[0].Expression);
                NoteKeptPlace(transform, arguments.Count > 1 ? arguments[1].Expression : null);
                Line(depth, "var " + moved + " = " + entity + ";");
                Line(depth, moved + ".SetParent(" + OrNone(arguments[0].Expression, ParentOf(arguments[0].Expression, arguments[0].Expression)) + (arguments.Count > 1 ? ", " + Expression(arguments[1].Expression) : "") + ");");
            }
            else
            {
                var set = (AssignmentExpressionSyntax)e;
                NoteFreed(transform, set.Right);
                Line(depth, "var " + moved + " = " + entity + ";");
                Line(depth, moved + ".SetParent(" + OrNone(set.Right, ParentOf(set.Right, set.Right)) + ");");
            }
            Line(depth, SettleLine(moved));
        }

        // What `DetachChildren` (Identity.Children) and a prefab made under a parent (Identity.Prefabs) add after the
        // change in their helpers, where turns go down
        string SettleHelperLine(string indent, string entity) => childrenTurn ? indent + SettleLine(entity) + "\n" : "";

        // ---- A Start of an object off as it would start ----

        // Unity starts an object before its first frame on: one off by then waits until it is first on. An object made
        // with others (a prefab's) starts as `Spawned` comes, once the queue its making was in has run, and a turn off of
        // an object above it in the same tick, or of itself, can be in that queue. So where turns go down, a class's
        // Start, and its copy for a turn, ask in their first line whether the object is off by its own flag or under one
        // that is, and hold themselves back as one made off at once does (Identity.Active.Pool): a turn on sends it again.
        bool ChildrenHoldStarts => childrenTurn && turnsOff;

        bool StartHeld(SyntaxNode syntax) => ChildrenHoldStarts && HoldsStarts && WritesStart(syntax);

        // Whether the code being written is a class's own Start, or its copy for a turn
        bool WritesStart() => (turning == Turning.None || turning == Turning.StartOn) && code?.Identity != null && code.Method != null && Has(code.Method, "On") && MessageOf(code.Method) == "Start";
        bool WritesStart(SyntaxNode syntax) => WritesStart() && syntax is MethodDeclarationSyntax declared && Same(model.GetDeclaredSymbol(declared), code.Method);

        void StartHeldPrelude(SyntaxNode syntax, int depth)
        {
            if (!StartHeld(syntax))
                return;
            string world = code.WorldName;
            Line(depth, "if (" + world + ".Has<" + InactiveSelfComponent + ">(this) || UnityEngine.AboveOff(" + world + ", this))");
            Line(depth, "{");
            Line(depth + 1, "this.Add(" + UnstartedComponent + ");");
            Line(depth + 1, "return;");
            Line(depth, "}");
        }

        // ...with the World, where the method has none of its own
        bool StartHeldWorld(string kind) => kind == "event" && ChildrenHoldStarts && HoldsStarts && WritesStart() && code.World == Access.None;

        // ---- What is declared ----

        // The event, the test of what is above an object and the handler, inside UnityEngine's namespace, where the C#
        // is a folder's: the build writes the same for a Unity project (compiler/cli/unity_active.inc, settle_text), from
        // every assembly's facts. `enabling`, `disabling`: whether a turn sends them; `unstarted`: whether a Start is held
        // back; `parts`: the packages' components an object that is off has (Identity.Active.Physics).
        static string SettleDeclarations(bool enabling, bool disabling, bool unstarted, IEnumerable<string> parts)
        {
            string bodies = string.Concat(parts.Select(p => ", " + p));
            var t = new StringBuilder();
            t.Append("\n");
            t.Append("    // Where objects are under others, a turn and a change of parent send the object Settle: its place in the scene,\n");
            t.Append("    // and that of every object under it, is worked out again as its turn in the tick's queue comes\n");
            t.Append("    event Settle { Entity of; }\n");
            t.Append("\n");
            t.Append("    // Whether an object above `at` is off by its own flag. A chain of parents from bytes that comes back on itself\n");
            t.Append("    // ends where the walk meets `mark` again.\n");
            t.Append("    bool AboveOff(World world, Entity at)\n");
            t.Append("    {\n");
            t.Append("        mut var up = world.Parent(at);\n");
            t.Append("        mut var mark = up;\n");
            t.Append("        mut var span = 1;\n");
            t.Append("        mut var walked = 0;\n");
            t.Append("        while (up != default)\n");
            t.Append("        {\n");
            t.Append("            if (world.Has<InactiveSelf>(up))\n");
            t.Append("                return true;\n");
            t.Append("            up = world.Parent(up);\n");
            t.Append("            walked += 1;\n");
            t.Append("            if (up == mark)\n");
            t.Append("                return false;\n");
            t.Append("            if (walked == span)\n");
            t.Append("            {\n");
            t.Append("                mark = up;\n");
            t.Append("                span = span * 2;\n");
            t.Append("                walked = 0;\n");
            t.Append("            }\n");
            t.Append("        }\n");
            t.Append("        return false;\n");
            t.Append("    }\n");
            t.Append("\n");
            t.Append("    // `of` and every object under it, depth first in Unity's order, passing over what is under an object off by its\n");
            t.Append("    // own flag: each is off where `of` or an object above it is off by its own, and on where none is. Each is told and\n");
            t.Append("    // given what it is, where it was so already too: what hears a turn runs only where it changes, and the last word\n");
            t.Append("    // the tick says of an object is the one it ends with. One going on is told as the walk reaches it, before what is\n");
            t.Append("    // under it; one going off as the walk leaves it, after what is under it (Unity's OnEnable comes before its\n");
            t.Append("    // children's, and its OnDisable after theirs). The walk goes down to a child only where it names the entity above\n");
            t.Append("    // as its parent, and never back to `of`, so it ends whatever links a world from bytes holds.\n");
            t.Append("    event(Settle settle) Settled(World world)\n");
            t.Append("    {\n");
            t.Append("        Entity none = default;\n");
            t.Append("        var from = settle.of;\n");
            t.Append("        bool off = world.Has<InactiveSelf>(from) || AboveOff(world, from);\n");
            t.Append("        mut var at = from;\n");
            t.Append("        while (true)\n");
            t.Append("        {\n");
            t.Append("            if (!off)\n");
            t.Append("            {\n");
            if (enabling)
                t.Append("                at.Send(Enabling { });\n");
            t.Append("                at.Remove(Inactive, Unawoken" + (unstarted ? ", Unstarted" : "") + bodies + ");\n");
            t.Append("            }\n");
            t.Append("            mut var down = world.FirstChild(at);\n");
            t.Append("            while (down != none && down != from && world.Parent(down) == at && world.Has<InactiveSelf>(down))\n");
            t.Append("                down = world.NextSibling(down);\n");
            t.Append("            if (down != none && down != from && world.Parent(down) == at)\n");
            t.Append("            {\n");
            t.Append("                at = down;\n");
            t.Append("                continue;\n");
            t.Append("            }\n");
            t.Append("            // `at` is left, everything under it told; then the one after it, or after the nearest above it that has one\n");
            t.Append("            while (true)\n");
            t.Append("            {\n");
            t.Append("                if (at == none)\n");
            t.Append("                    return;\n");
            t.Append("                if (off)\n");
            t.Append("                {\n");
            if (disabling)
                t.Append("                    at.Send(Disabling { });\n");
            t.Append("                    at.Add(Inactive" + bodies + ");\n");
            t.Append("                }\n");
            t.Append("                if (at == from)\n");
            t.Append("                    return;\n");
            t.Append("                mut var after = world.NextSibling(at);\n");
            t.Append("                var above = world.Parent(at);\n");
            t.Append("                while (after != none && after != from && world.Parent(after) == above && world.Has<InactiveSelf>(after))\n");
            t.Append("                    after = world.NextSibling(after);\n");
            t.Append("                if (after != none && after != from && world.Parent(after) == above)\n");
            t.Append("                {\n");
            t.Append("                    at = after;\n");
            t.Append("                    break;\n");
            t.Append("                }\n");
            t.Append("                at = above;\n");
            t.Append("            }\n");
            t.Append("        }\n");
            t.Append("    }\n");
            return t.ToString();
        }

        string ChildrenDeclarations() => Settles ? SettleDeclarations(EnablingHeard, DisablingHeard, HoldsStarts, OffComponents()) : "";

        // The facts' keys: the build declares the event and writes its handler, with the packages' components an object
        // that is off has (the union of every assembly's)
        string SettleFacts()
        {
            // (the build writes the packages' Off parts from the packages the game has, as the lowering's turns add them)
            return Settles ? ",\n  \"settles\": true" : "";
        }
    }
}
