// What is above an entity, as Unity's Transform says it: `transform.parent` read, tested and set, `SetParent`,
// `transform.root`, `IsChildOf`. The simulation keeps each entity's parent, which its World answers
// (`world.Parent(entity)`) and the entity changes (`entity.SetParent(parent, worldPositionStays)`, at the end of the
// tick); it keeps no list of an entity's children, so what goes down the hierarchy is refused, with what to write.
//
// The objects at the top of a Unity scene are under the scene's own entity, which is no object: their parent is null, and
// each is its own root, as in Unity. The build marks that entity (UnityEngine.SceneTop) where the facts say the code asks
// (`"sceneTop": true`), and the objects that are in a plain GameObject the match has nothing of (UnityEngine.Grouped): in
// Unity that is above them, so what is above those is some object, and none their own root. A folder's C#, which has no
// scenes, asks nothing.
//
// A Transform that is another entity's (`target.transform`, `transform.parent`, `transform.root`) names that entity:
// its members go through the World as a reference's do (Identity.Places), and as a value it is the entity.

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
        // The members of Unity's Transform that ask or change what is above the entity: nothing of its Transform's own
        // values, so a method that uses only these is not handed the Transform.
        static readonly HashSet<string> TransformAbove = new HashSet<string>(StringComparer.Ordinal) { "parent", "root", "SetParent", "IsChildOf" };

        // (SetAsFirstSibling, SetSiblingIndex: Identity.Names has GetSiblingIndex and SetAsLastSibling)
        const string Siblings = "isn't available in simulated code. Use `SetAsLastSibling()` to move this one last, or keep the order in a field, like `public int slot;`";

        // `t.parent`, `t.root`
        bool IsAbove(ISymbol symbol) =>
            symbol is IPropertySymbol p && (p.Name == "parent" || p.Name == "root") && IsUnity(p.ContainingType) && p.ContainingType.Name == "Transform";

        string UnityRootOf() => Use("UnityRootOf", said: ".transform.root", code:
            "// Unity's transform.root: the entity at the top of what `from` is under; itself where it has no parent.\n" +
            (inProject ? "// A scene's own entity is no object: what is at the top of the scene is its own root, and what is in a plain\n" +
                "// GameObject there isn't.\n" : "") +
            "Entity UnityRootOf(World world, Entity from)\n" +
            "{\n" +
            "    mut var at = from;\n" +
            "    mut var above = world.Parent(at);\n" +
            "    while (above != default" + (inProject ? " && (!world.Has<" + SceneTopComponent + ">(above) || world.Has<" + GroupedComponent + ">(at))" : "") + ")\n" +
            "    {\n" +
            "        at = above;\n" +
            "        above = world.Parent(at);\n" +
            "    }\n" +
            "    return at;\n" +
            "}\n");

        const string SceneTopComponent = "UnityEngine.SceneTop", GroupedComponent = "UnityEngine.Grouped";

        // Whether the code asks what is above an object where a scene's own entity can be (NameFacts)
        bool AsksSceneTop => inProject && (helpers.ContainsKey("UnityRootOf") || helpers.ContainsKey("UnityParentOf"));

        // `transform.parent` as an object, in a Unity project. (It is handed what is above, which is asked of the entity where
        // the code is: purrc knows the link up from a method's own entity by `world.Parent(this)` there, and says it as C#
        // does. So what the helper gives is said as what it is handed is: ".")
        string UnityParentOf() => Use("UnityParentOf", said: ".", code:
            "// Unity's transform.parent: `above`, what `of` is under; none where that is its scene's own entity, which is no\n" +
            "// object, but for one in a plain GameObject there, which has something above it.\n" +
            "Entity UnityParentOf(World world, Entity above, Entity of)\n" +
            "{\n" +
            "    return world.Has<" + SceneTopComponent + ">(above) && !world.Has<" + GroupedComponent + ">(of) ? default : above;\n" +
            "}\n");

        // ...of an object that code takes from somewhere, so that it is taken once
        string UnityParentOfOne()
        {
            UnityParentOf();
            return Use("UnityParentOfOne", said: ".transform.parent", code:
                "// Unity's transform.parent of an entity worked out once\n" +
                "Entity UnityParentOfOne(World world, Entity of)\n" +
                "{\n" +
                "    return UnityParentOf(world, world.Parent(of), of);\n" +
                "}\n");
        }

        // What a parent is asked for that a scene's own entity answers as none does: its place, its parent, a component of it
        static readonly HashSet<string> SameOfNone = new HashSet<string>(StringComparer.Ordinal)
        {
            "position", "localPosition", "localRotation", "localScale", "localEulerAngles", "rotation", "eulerAngles", "right", "up", "forward",
            "lossyScale", "localToWorldMatrix", "worldToLocalMatrix", "TransformPoint", "InverseTransformPoint", "TransformDirection",
            "InverseTransformDirection", "TransformVector", "InverseTransformVector", "parent", "GetComponent",
        };

        static bool AskedThrough(ExpressionSyntax above)
        {
            SyntaxNode at = above;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent is MemberAccessExpressionSyntax of && of.Expression == at && SameOfNone.Contains(of.Name.Identifier.ValueText);
        }

        string UnityIsChildOf() => Use("UnityIsChildOf",
            "// Unity's transform.IsChildOf(parent): whether `parent` is the entity or is above it, at any depth.\n" +
            "bool UnityIsChildOf(World world, Entity child, Entity parent)\n" +
            "{\n" +
            "    mut var at = child;\n" +
            "    while (at != default)\n" +
            "    {\n" +
            "        if (at == parent)\n" +
            "            return true;\n" +
            "        at = world.Parent(at);\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n");

        // `t.parent` and `t.root` as the entity they name: asked of the World, from the entity `t` is of.
        string AboveEntity(ExpressionSyntax e, IPropertySymbol up)
        {
            var of = ReceiverOf(e);
            NoteAsked(linksAsked, of);
            string below = of == null || code != null && IsSelfTransform(of, code) ? OwnEntity(e) : ObjectEntity(of) ?? KeptAsValue(e, of);
            if (code != null && (of == null || IsSelfTransform(of, code)))
                AsksAbove(e, up.Name);
            if (up.Name == "root")
                return UnityRootOf() + "(" + TheWorld(e) + ", " + below + ")";
            string above = TheWorld(e) + ".Parent(" + below + ")";
            if (inProject && !AskedThrough(e) && of != null && !Calm(of)) // (`waiting.Dequeue().transform.parent`: named once)
                return UnityParentOfOne() + "(" + TheWorld(e) + ", " + below + ")";
            return inProject && !AskedThrough(e) ? UnityParentOf() + "(" + TheWorld(e) + ", " + above + ", " + below + ")" : above;
        }

        // What is above the code's own entity is asked of the World, which a method that changes its own `transform`
        // then reads other entities through: purrc keeps it on one thread. Not for `parent` alone, which is the link
        // up from the entity (`world.Parent(this)`) and reads no entity's Transform: so the hint is held to purrc's
        // schedule (asks), and said where purrc's reason is a read of other entities'.
        const string OthersKeep = "it changes Transform and reads other entities'";

        void AsksAbove(SyntaxNode at, string member)
        {
            if (!Threaded || !MovesItself)
                return;
            ReportThread(at, "PCS0908", $"`transform.{member}` reads the entity's parents, and `{code.Said}` changes its own `transform`, so it runs on one thread. Read it in another method, and keep the answer in a field (`public bool held;`).", asks: OthersKeep);
        }

        // The entity a Transform or a GameObject is of, as Purr: the code's own, another's (`target.transform`,
        // `target.gameObject`), what is above one (`.parent`, `.root`), an identity (its entity), `null` (no entity).
        // One the code keeps (a field, a local, a parameter) is an Entity as it is. Null for what is neither a
        // Transform, a GameObject nor an identity.
        string ObjectEntity(ExpressionSyntax e)
        {
            e = Strip(e);
            if ((ChainValue(e) ?? NamedByTest(e)) is string kept) // (Lowerer.Forms.Chained.cs, Lowerer.Maybe.cs)
                return kept;
            if (IsNull(e) || e.IsKind(SyntaxKind.DefaultLiteralExpression))
                return "default";
            var type = model.GetTypeInfo(e).Type;
            if (type is INamedTypeSymbol identity && IsIdentity(identity))
                return EntityText(e);
            if (!IsEntityObject(type))
                return null;
            var symbol = model.GetSymbolInfo(e).Symbol;
            if (symbol is IPropertySymbol p && IsUnity(p.ContainingType) && (p.Name == "transform" || p.Name == "gameObject") || IsAbove(symbol)
                || symbol is ILocalSymbol alias && code != null && code.TransformAliases.Contains(alias))
                return EntityText(e);
            return AsItLowers(e);
        }

        // `transform.parent == null`, `transform.parent == other.transform`, `transform.root != transform`: whether two
        // Transforms (or GameObjects) are of one entity, and whether there is one.
        string ObjectCompare(BinaryExpressionSyntax b)
        {
            if (!IsEntityObject(model.GetTypeInfo(b.Left).Type) && !IsEntityObject(model.GetTypeInfo(b.Right).Type))
                return null;
            string left = ObjectEntity(b.Left), right = ObjectEntity(b.Right);
            if (left == null || right == null)
                return null;
            if (NamesNone(b.Left) != NamesNone(b.Right))
                return ObjectThere(NamesNone(b.Right) ? b.Left : b.Right, NamesNone(b.Right) ? left : right, b.IsKind(SyntaxKind.NotEqualsExpression));
            return left + " " + b.OperatorToken.Text + " " + right;
        }

        // ---- Whether an object there was is there now ----

        // What names an object by its entity alone, whatever components that has: a Transform, a GameObject, a collider.
        // (An identity, a body or a joint is tested by its component: IsThere, JointThere)
        static bool IsObjectNamed(ITypeSymbol type) => IsEntityObject(type) || IsColliderPart(type);

        // `null`, or C#'s `default` (`default(Transform)`) where an object goes
        static bool NamesNone(ExpressionSyntax e) => IsNull(e) || Strip(e).IsKind(SyntaxKind.DefaultLiteralExpression) || Strip(e) is DefaultExpressionSyntax;

        // Whether the object a kept Transform, GameObject or collider names is there, as Unity's `!= null` asks: one that
        // was destroyed is null, so its World is asked. What the tick itself gave (`transform.parent`, a query's answer)
        // is there or is none, as nothing is destroyed before the tick ends, and is compared with no lookup.
        string ObjectThere(ExpressionSyntax e, string entity, bool there) =>
            GivenNow(e, code, 0) ? entity + (there ? " != default" : " == default") : (there ? "" : "!") + TheWorld(e) + ".Exists(" + entity + ")";

        // Whether what an expression names was given by the simulation this tick, so it names an object that is there or
        // none: Unity's own answers (a parent, a child, a query's hits, what Find and GetComponent give, an object just
        // spawned), and a local that is only ever set to such. One a field, a list or a parameter holds may be of any
        // tick, and so may a coroutine's local that it reads after a wait.
        bool GivenNow(ExpressionSyntax e, Facts f, int depth)
        {
            if (f == null || depth > 8)
                return false;
            var m = f.Model;
            e = Strip(e);
            if (NamesNone(e) || IsSelfTransform(e, f) || IsSelfGameObject(e, f))
                return true;
            switch (e)
            {
                case ConditionalExpressionSyntax either:
                    return GivenNow(either.WhenTrue, f, depth + 1) && GivenNow(either.WhenFalse, f, depth + 1);
                case CastExpressionSyntax cast:
                    return GivenNow(cast.Expression, f, depth + 1);
                case ElementAccessExpressionSyntax element: // `hits[i]`
                    return GivenNow(element.Expression, f, depth + 1);
                case InvocationExpressionSyntax call:
                    return m.GetSymbolInfo(call).Symbol is IMethodSymbol asked && IsUnitys(asked.ContainingType);
            }
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (IsAbove(symbol))
                return true;
            // `hit.collider`, `hit.transform`, `found.gameObject`: of what the tick gave
            if (symbol is IPropertySymbol part && IsUnitys(part.ContainingType))
                return ReceiverOf(e) is ExpressionSyntax of && GivenNow(of, f, depth + 1);
            return symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.Length == 1
                && !WaitsBetween(local.DeclaringSyntaxReferences[0].GetSyntax(), e, f) && LocalGivenNow(local, f, depth);
        }

        // Whether code can wait for a later tick between where a local is declared and where it is read: a wait written
        // between the two, or one in a loop that reads it again
        static bool WaitsBetween(SyntaxNode declared, SyntaxNode read, Facts f)
        {
            if (f.Method == null || !IsWaiting(f.Method))
                return false;
            int from = declared.SpanStart, to = read.SpanStart;
            foreach (var loop in read.Ancestors())
                if (loop.SpanStart > from && loop is WhileStatementSyntax or ForStatementSyntax or DoStatementSyntax or CommonForEachStatementSyntax)
                    to = Math.Max(to, loop.Span.End);
            return f.Code.DescendantNodes().Any(n => n is AwaitExpressionSyntax or YieldStatementSyntax && n.SpanStart > from && n.SpanStart < to);
        }

        static bool IsUnitys(INamedTypeSymbol type) =>
            IsUnity(type) || IsIdentityBase(type) || IsUnityPhysics2D(type) || IsPurrPhysicsScene(type) || IsPurrPhysicsScene2D(type);

        // ...and a local: what it is declared with, what a loop gives it, what a call of Unity's fills it with (`out var
        // hit`), and everything it is set to after
        bool LocalGivenNow(ILocalSymbol local, Facts f, int depth)
        {
            var m = f.Model;
            bool filled(ArgumentSyntax given) =>
                given.Parent?.Parent is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol asked && IsUnitys(asked.ContainingType);
            switch (local.DeclaringSyntaxReferences[0].GetSyntax())
            {
                case VariableDeclaratorSyntax declared when declared.Initializer == null || GivenNow(declared.Initializer.Value, f, depth + 1):
                    break;
                case ForEachStatementSyntax loop when IsTransformType(m.GetTypeInfo(loop.Expression).Type) || GivenNow(loop.Expression, f, depth + 1):
                    break;
                case SingleVariableDesignationSyntax named when named.Parent is DeclarationExpressionSyntax { Parent: ArgumentSyntax given } && filled(given):
                    break;
                default:
                    return false;
            }
            bool isIt(ExpressionSyntax target) =>
                Strip(target) is IdentifierNameSyntax id && id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local);
            foreach (var node in f.Code.DescendantNodes())
            {
                if (node is AssignmentExpressionSyntax set && isIt(set.Left) && !GivenNow(set.Right, f, depth + 1)
                    || node is ArgumentSyntax argument && !argument.RefKindKeyword.IsKind(SyntaxKind.None) && isIt(argument.Expression) && !filled(argument))
                    return false;
            }
            return true;
        }

        // Whether code asks if the object an expression names is there, where its World has to say: compared with null,
        // where a bool goes, before a `?.` or a `??` (Facts)
        bool AsksThere(ExpressionSyntax e, Facts f)
        {
            var type = f.Model.GetTypeInfo(e).Type;
            bool joint = IsAnyJoint(type); // (its World says each time: JointThere)
            if (e is ParenthesizedExpressionSyntax || NamesNone(e) || !joint && !IsObjectNamed(type) || f.Model.GetSymbolInfo(e).Symbol is INamedTypeSymbol)
                return false;
            if (e.Parent is MemberAccessExpressionSyntax member && member.Name == e) // `hit.collider` is asked as a whole
                return false;
            return TestedThere(e, f.Model) && !IsPrefabValue(e, f.Model) && GodotTreeOf(e, f.Model, out _) == GodotTree.None && (joint || !GivenNow(e, f, 0));
        }

        // ...by where it stands alone: beside a `==` with null, before a `?.`, where a bool goes
        static bool TestedThere(ExpressionSyntax e, CachedModel m)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is PostfixUnaryExpressionSyntax u && u.IsKind(SyntaxKind.SuppressNullableWarningExpression))
                at = at.Parent;
            return m.GetTypeInfo(e).ConvertedType?.SpecialType == SpecialType.System_Boolean || at.Parent switch
            {
                BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression) => NamesNone(b.Left) != NamesNone(b.Right),
                BinaryExpressionSyntax either when either.IsKind(SyntaxKind.CoalesceExpression) => either.Left == at,
                AssignmentExpressionSyntax filled when filled.IsKind(SyntaxKind.CoalesceAssignmentExpression) => filled.Left == at,
                IsPatternExpressionSyntax pattern => pattern.Expression == at,
                ConditionalAccessExpressionSyntax maybe => maybe.Expression == at,
                _ => false,
            };
        }

        // `transform.parent` and `transform.root` where a value is wanted: the entity, or whether there is one
        // (`if (transform.parent)`).
        string AboveValue(ExpressionSyntax m)
        {
            if (IsChanged(m))
                return RefuseAt(m, "PCS0528", $"Put `{m} = ...;` on its own line, or call `SetParent`.");
            string entity = EntityText(m);
            return model.GetTypeInfo(m).ConvertedType?.SpecialType == SpecialType.System_Boolean ? "(" + entity + " != default)" : entity;
        }

        // The entity `t.SetParent(...)`, `t.parent = ...` and `t.IsChildOf(...)` are asked of.
        string AboveOf(SyntaxNode at, ExpressionSyntax transform) =>
            transform == null || code != null && IsSelfTransform(transform, code) ? OwnEntity(at) : ObjectEntity(transform) ?? KeptAsValue(at, transform);

        // The entity a SetParent moves. A function's own entity is a plain Entity (`self`), which could be any for all
        // purrc knows: any entity could then be under a parent, and a method that writes its place in the world
        // would lose its threads for it. So it is said to be the function's class, `Entity<Climber>(self)`, as `this`
        // is known to be in the method Purr runs. (One more lookup for the call, which is rare; a function's other
        // uses of `self` stay plain: References, Said.)
        string ChildOf(SyntaxNode at, ExpressionSyntax transform)
        {
            NoteTaken(transform);
            string entity = AboveOf(at, transform);
            bool own = transform == null || code != null && IsSelfTransform(transform, code);
            return own && code != null && !code.HasThis && code.Self != null && entity == code.Own
                ? "Entity<" + ComponentName(code.Self.Type) + ">(" + entity + ")"
                : entity;
        }

        // `target.transform`, `target.gameObject`: Unity throws where there is no `target`. Another value (a Transform or a
        // GameObject the code keeps, `cond ? seat.transform : null`) may be null there, which Destroy and SetParent take
        // without a word, so purrc says nothing of it (`Maybe`)
        string OrNone(ExpressionSyntax given, string entity) =>
            entity == "default" || entity == "this" || code != null && entity == code.Own
            || Strip(given) is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "transform" or "gameObject" } } }
                ? entity : "Maybe(" + entity + ")";

        string ParentOf(SyntaxNode at, ExpressionSyntax parent) =>
            ObjectEntity(parent) ?? RefuseAt(at, "PCS0515", $"`{parent}` is a stored Transform, which simulated code can't use. Name the parent through its entity, like `other.transform`, or use `null` for none.");

        // What a Transform's local place is written with
        static readonly HashSet<string> LocalPlaces = new HashSet<string>(StringComparer.Ordinal) { "localPosition", "localRotation", "localEulerAngles", "SetLocalPositionAndRotation" };

        // `t.SetParent(rig); t.localPosition = seat;`: in Unity the entity is under its parent at once, and the line
        // after places it there. Here it is when the tick ends, and the place in the world SetParent keeps is the one
        // that line gave it under what it was under before: what the line wrote would be lost. With the place not kept
        // (`SetParent(rig, false)`) the two are Unity's. Said of the statements after it in its own list, up to a wait.
        void LocalPlaceLost(ExpressionSyntax set, ExpressionSyntax moved, ExpressionSyntax parent, ExpressionSyntax stays)
        {
            if (code == null || stays != null && !Strip(stays).IsKind(SyntaxKind.TrueLiteralExpression) || !(set.Parent is ExpressionStatementSyntax line) || !(line.Parent is BlockSyntax block))
                return;
            bool own = moved == null || IsSelfTransform(moved, code);
            string key = !own && TransformOf(moved, code) is Held held ? KeyOf(held) : null;
            if (!own && key == null)
                return;
            foreach (var next in block.Statements.Skip(block.Statements.IndexOf(line) + 1))
            {
                if (next.DescendantNodesAndSelf().Any(n => n is YieldStatementSyntax || n is AwaitExpressionSyntax))
                    return;
                foreach (var name in next.DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax)).OfType<SimpleNameSyntax>().Where(n => LocalPlaces.Contains(n.Identifier.ValueText)))
                {
                    if (!(name.Parent is MemberAccessExpressionSyntax place) || place.Name != name || !(place.Parent is AssignmentExpressionSyntax written && written.Left == place || place.Parent is InvocationExpressionSyntax)
                        || !(model.GetSymbolInfo(place).Symbol is ISymbol member) || !IsUnity(member.ContainingType) || member.ContainingType.Name != "Transform")
                        continue;
                    if (own ? !IsSelfTransform(place.Expression, code) : !(TransformOf(place.Expression, code) is Held other) || KeyOf(other) != key)
                        continue;
                    string of = moved == null ? "transform" : moved.ToString();
                    Report(set, "PCS0589", $"`{set}` recalculates the local position when the tick ends, so `{place}` on line {place.GetLocation().GetLineSpan().StartLinePosition.Line + 1} would be lost. Keep it with `{of}.SetParent({parent}, false);`.");
                    return;
                }
            }
        }

        // `transform.parent = other.transform;`: SetParent with the place in the world kept, as Unity's is.
        string ParentSet(AssignmentExpressionSyntax a, MemberAccessExpressionSyntax up)
        {
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) || !(a.Parent is ExpressionStatementSyntax || a.Parent is ArrowExpressionClauseSyntax || IsChainLine(a)))
                return RefuseAt(a, "PCS0528", $"Put `{up} = ...;` on its own line.");
            LocalPlaceLost(a, up.Expression, a.Right, null);
            NoteFreed(up.Expression, a.Right);
            return ChildOf(a, up.Expression) + ".SetParent(" + OrNone(a.Right, ParentOf(a.Right, a.Right)) + ")";
        }

        // `transform.SetParent(p)`, `transform.SetParent(p, worldPositionStays)`, `transform.IsChildOf(p)`
        string AboveCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != method.Parameters.Length)
                return RefuseAt(call, "PCS0515", $"Pass `transform.{method.Name}`'s arguments in order, without names.");
            var receiver = ReceiverOf(call);
            string entity = AboveOf(call, receiver), parent = ParentOf(arguments[0].Expression, arguments[0].Expression);
            if (method.Name == "IsChildOf")
            {
                if (code != null && (receiver == null || IsSelfTransform(receiver, code)))
                    AsksAbove(call, "IsChildOf");
                return UnityIsChildOf() + "(" + TheWorld(call) + ", " + entity + ", " + parent + ")";
            }
            LocalPlaceLost(call, receiver, arguments[0].Expression, arguments.Count > 1 ? arguments[1].Expression : null);
            NoteKeptPlace(receiver, arguments.Count > 1 ? arguments[1].Expression : null);
            NoteFreed(receiver, arguments[0].Expression);
            return ChildOf(call, receiver) + ".SetParent(" + OrNone(arguments[0].Expression, parent) + (arguments.Count > 1 ? ", " + Expression(arguments[1].Expression) : "") + ")";
        }
    }
}
