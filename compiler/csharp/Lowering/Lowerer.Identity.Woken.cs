// `DontDestroyOnLoad(gameObject);` in a message Unity runs as an object is made (`Awake`, `OnEnable`, `Start`), which is
// plain C# where it isn't marked. Unity keeps the GameObject on each machine by it, and the match keeps its entity by a
// handler written for the class, `Radio_Keeps`, or by the one its `Instance = this;` has (Identity.Statics, OneKept).
//
// Unity keeps only an object at the top of its scene, so a manager under another (one of a prefab that holds them all)
// comes out from under it first, `transform.SetParent(null);`: so does its entity, in either handler. The identity's
// facts say so of any code that does it (`leavesParent`), as the bake refuses a class that keeps its object on one that
// isn't at the top, and can't know where the object is by then.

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
        // The classes whose objects some code takes out from under their parent, and whether some does so to objects of a
        // class it doesn't say (`hit.transform.SetParent(null)`, `transform.DetachChildren()`)
        readonly HashSet<INamedTypeSymbol> sceneFreed = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
        bool sceneFreesAny;

        // `moved.SetParent(parent)`, null for the code's own: noted where `parent` is none
        void NoteFreed(ExpressionSyntax moved, ExpressionSyntax parent)
        {
            if (!NamesNone(parent))
                return;
            var type = moved == null ? code?.Identity?.OriginalDefinition : ClassOfObject(moved);
            if (type != null)
                sceneFreed.Add(type);
            else
                sceneFreesAny = true;
        }

        // The facts' `leavesParent` of an identity whose code keeps its objects: they can be at the top of their scene by
        // then, wherever the file has them (the bake's check_identities; compiler/cli/unity_assets.c). A class above it that
        // is another assembly's may be the one that keeps them
        string LeavesParentKey(INamedTypeSymbol identity, Func<string, string> path) =>
            (sceneFreesAny || Lineage(identity).Any(l => sceneFreed.Contains(l.OriginalDefinition)))
            && Lineage(identity).Any(l => l.DeclaringSyntaxReferences.Length == 0 || KeepsKey(l, path).Length > 0) ? "      \"leavesParent\": true,\n" : "";

        // The object's own Transform in plain C#: `transform`, `this.transform`, `gameObject.transform`
        static bool IsOwnTransform(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            if (e is MemberAccessExpressionSyntax access)
            {
                var of = Strip(access.Expression);
                return access.Name.Identifier.ValueText == "transform"
                    && (of is ThisExpressionSyntax || IsOwnMember(of is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax } own ? own.Name : of, "gameObject", m));
            }
            return IsOwnMember(e, "transform", m);
        }

        static bool IsOwnMember(ExpressionSyntax e, string name, CachedModel m) =>
            e is IdentifierNameSyntax own && own.Identifier.ValueText == name && m.GetSymbolInfo(own).Symbol is IPropertySymbol p && InUnity(p.ContainingType);

        // `transform.SetParent(null)`, `transform.SetParent(null, false)` and `transform.parent = null` of the object's
        // own, with what is said of its place in the world (`false`: not kept), or null
        static bool LeavesParent(ExpressionSyntax e, CachedModel m, out string stays)
        {
            stays = null;
            switch (Strip(e))
            {
                case AssignmentExpressionSyntax set when set.IsKind(SyntaxKind.SimpleAssignmentExpression) && NamesNone(set.Right):
                    return Strip(set.Left) is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "parent" } } } up && IsOwnTransform(up.Expression, m);
                case InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "SetParent" } } } called } call:
                    var given = call.ArgumentList.Arguments;
                    if (given.Count == 0 || given.Count > 2 || !NamesNone(given[0].Expression) || !IsOwnTransform(called.Expression, m))
                        return false;
                    if (given.Count == 2 && Strip(given[1].Expression).IsKind(SyntaxKind.FalseLiteralExpression))
                        stays = "false";
                    return true;
            }
            return false;
        }

        // The lines the match runs for a message Unity runs that keeps its object at `keep`: its entity comes out from
        // under its parent where the message has the object do so first, and leaves its scene
        void WokenKeep(INamedTypeSymbol owner, MethodDeclarationSyntax holder, SyntaxNode keep, CachedModel m, int depth = 1)
        {
            foreach (var line in holder.Under<ExpressionStatementSyntax>().Where(s => s.SpanStart < keep.SpanStart))
            {
                if (!LeavesParent(line.Expression, m, out var stays))
                    continue;
                sceneTaken.Add(owner.OriginalDefinition);
                if (stays == "false" && inProject)
                    placesAsked.Classes.Add(owner.OriginalDefinition); // Its place under its parent is what it keeps
                Line(depth, "this.SetParent(default" + (stays == null ? "" : ", " + stays) + ");");
                if (childrenTurn)
                    Line(depth, SettleLine("this"));
                break;
            }
            sceneChanges = true;
            Line(depth, "Scene.Keep(this, " + Quote(KeepWords(keep, owner.Name)) + ");");
        }

        // The classes whose objects come out from under their parent in a message Unity runs as they are made, whether the
        // match does it too or not
        void NoteWoken()
        {
            foreach (var tree in GameTrees("SetParent", "parent"))
            {
                var m = ModelOf(tree);
                foreach (var syntax in tree.Declared<MethodDeclarationSyntax>().Where(s => BirthMessages.Contains(s.Identifier.ValueText)))
                    if (m.GetDeclaredSymbol(syntax) is IMethodSymbol { IsStatic: false } method && IsIdentity(method.ContainingType)
                        && syntax.Under<ExpressionSyntax>().Any(e => LeavesParent(e, m, out _)))
                        sceneFreed.Add(method.ContainingType.OriginalDefinition);
            }
        }

        // The class's own messages of those, which Unity runs: not marked, so not the simulation's
        IEnumerable<(IMethodSymbol Method, MethodDeclarationSyntax Syntax, CachedModel Model)> WakingMessages(INamedTypeSymbol owner)
        {
            foreach (var method in owner.GetMembers().OfType<IMethodSymbol>())
            {
                if (method.IsStatic || method.Parameters.Length > 0 || !BirthMessages.Contains(method.Name) || Entries.Any(k => Has(method, k)))
                    continue;
                foreach (var syntax in method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>())
                    if (!IsShownTree(syntax.SyntaxTree) && (syntax.Body != null || syntax.ExpressionBody != null))
                        yield return (method, syntax, ModelOf(syntax.SyntaxTree));
            }
        }

        // The line by which a message Unity runs as an object is made keeps it, where the match can do the same: each time
        // the message runs, or each time it sets a static that is the one of its class (`Instance`). Null where there is
        // none, or where a condition of its own says whether it runs, which can be of what one machine has (PlainKeeps)
        ExpressionSyntax FollowedKeep(MethodDeclarationSyntax holder, CachedModel m)
        {
            foreach (var one in ones.Values)
                if (one.At.SyntaxTree == holder.SyntaxTree && holder.Span.Contains(one.At.Span))
                    return KeepsWith(one.At, holder, m);
            return KeepsAlways(holder, m);
        }

        ExpressionSyntax KeepsAlways(MethodDeclarationSyntax method, CachedModel m)
        {
            if (method.ExpressionBody != null)
                return KeepsAcrossScenes(method.ExpressionBody.Expression, m) ? method.ExpressionBody.Expression : null;
            return In(method.Body);

            ExpressionSyntax In(BlockSyntax block)
            {
                foreach (var line in block?.Statements ?? default)
                {
                    if (line is ExpressionStatementSyntax said && KeepsAcrossScenes(said.Expression, m))
                        return said.Expression;
                    if (InPlay(line) is StatementSyntax inner)
                    {
                        var found = inner is ExpressionStatementSyntax one ? KeepsAcrossScenes(one.Expression, m) ? one.Expression : null : In(inner as BlockSyntax);
                        if (found != null)
                            return found;
                    }
                    if (WaysOut(line))
                        return null;
                }
                return null;
            }
        }

        // The keep that runs where `at`, the line that sets the static, does: in its block or in one around it, with no way
        // out between them
        ExpressionSyntax KeepsWith(SyntaxNode at, MethodDeclarationSyntax holder, CachedModel m)
        {
            foreach (var line in holder.Under<ExpressionStatementSyntax>().Where(l => KeepsAcrossScenes(l.Expression, m)))
            {
                StatementSyntax part = line;
                while (part.Parent is StatementSyntax up && !(up is BlockSyntax && up.Span.Contains(at.Span)) && InPlay(up) != null)
                    part = up;
                if (!(part.Parent is BlockSyntax block) || !block.Span.Contains(at.Span))
                    continue;
                var before = block.Statements.TakeWhile(s => s != part).ToList();
                int set = before.FindIndex(s => s.Span.Contains(at.Span));
                if (set < 0 || !before.Skip(before[set] == at ? set + 1 : set).Any(WaysOut))
                    return line.Expression;
            }
            return null;
        }

        // A block, or `if (Application.isPlaying)` with no else, which is so wherever a match runs: what runs with it
        static StatementSyntax InPlay(StatementSyntax line) =>
            line is BlockSyntax ? line : line is IfStatementSyntax { Else: null } test && IsPlaying(test.Condition) ? test.Statement : null;

        static bool IsPlaying(ExpressionSyntax e) =>
            Strip(e) is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "isPlaying" } } } playing && LastName(playing.Expression) == "Application";

        // Whether a line can end the method, but for one that does so only where nothing plays
        static bool WaysOut(StatementSyntax line) =>
            !(line is IfStatementSyntax { Else: null } test && Strip(test.Condition) is PrefixUnaryExpressionSyntax not && not.IsKind(SyntaxKind.LogicalNotExpression) && IsPlaying(not.Operand))
            && line.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax)).Any(n => n is ReturnStatementSyntax || n is ThrowStatementSyntax || n is YieldStatementSyntax);

        // `DontDestroyOnLoad(gameObject)` in plain C# that the match doesn't follow: it would keep this machine's GameObject,
        // and the entity it shows would go with its scene on every machine. An error, as `Destroy(gameObject)` there is
        void PlainKeeps(SyntaxNode body, CachedModel m, IMethodSymbol method, string name)
        {
            if (IsGodotHost || method.IsStatic || !IsIdentity(method.ContainingType) || !MayHave(body.SyntaxTree, "DontDestroyOnLoad"))
                return;
            bool message = IsHostMessage(method);
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (viewChangesSaid.Contains(call) || !KeepsAcrossScenes(call, m))
                    continue;
                if (body is MethodDeclarationSyntax holder && !MovedToPlain(method) && method.Parameters.Length == 0 && BirthMessages.Contains(method.Name) && FollowedKeep(holder, m) != null)
                    return;
                string instead = message ? InsteadOfMessage(name, null, method) : null;
                Report(call, "PCS0532", $"`{Brief(WholeCall(call))}` would only keep this machine's copy of this entity across scene loads: the match's goes with its scene"
                    + (MovedToPlain(method) ? ". Keep it in a [Simulate], [On<T>] or [Command] method."
                        : instead != null ? (BirthMessages.Contains(method.Name) ? $", as only this machine knows whether `{name}` gets to this line" : "") + ". " + instead + "."
                        : method.MethodKind == MethodKind.Ordinary && !message ? $", as nothing the simulation runs calls `{name}`. Call it from a [Simulate] or [On<T>] method, or make it a command: `[Command] void {name}(..., [Sender] PlayerID sender = default)`."
                        : ". Put it in a [Command] method and call that here."));
            }
        }

        // After the statics, whose `Instance` has the line in a handler of its own
        void WokenKeeps()
        {
            if (IsGodotHost)
                return;
            NoteWoken();
            foreach (var tree in GameTrees("DontDestroyOnLoad"))
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                {
                    if (!(m.GetDeclaredSymbol(declared) is INamedTypeSymbol owner) || !IsIdentity(owner) || owner.IsGenericType)
                        continue;
                    foreach (var (method, syntax, model) in WakingMessages(owner))
                        if (syntax.SyntaxTree == tree && declared.Span.Contains(syntax.Span) && !oneHolders.Contains(syntax) && FollowedKeep(syntax, model) is ExpressionSyntax keep)
                            WokenKeeps(owner, method, syntax, keep, model);
                }
            }
        }

        void WokenKeeps(INamedTypeSymbol owner, IMethodSymbol method, MethodDeclarationSyntax syntax, ExpressionSyntax keep, CachedModel m)
        {
            From(keep);
            Into(SpaceOf(owner), owner);
            string name = MessageName(owner, "Keeps"), key = space + "/" + name;
            if (names.TryGetValue(key, out var other))
            {
                Report(keep, "PCS0019", $"The simulation needs the name `{name}` for this line, and {Where(other)} declares one too. Rename that.");
                return;
            }
            names[key] = method;
            if (output.Length > 0)
                output.Append('\n');
            // A class under this one with a message of its own by the name runs that in its place, unless it calls this one
            string below = string.Concat(Subtree(owner).Skip(1).Where(c => HidesMessage(c, owner, method.Name)).Select(c => ", without " + ComponentName(c)));
            Line(0, $"// `{keep}` in `{owner.Name}`'s `{method.Name}`, which Unity runs on each machine: the match keeps a `{owner.Name}` too, as it is made");
            if (method.Name == "Awake" && Ordered("Before", owner, "Awake", "OnEnable") is string before)
                Line(0, before);
            Line(0, $"event(EarlySpawned) {name}(with {ComponentName(owner)}{below})");
            Line(0, "{");
            WokenKeep(owner, syntax, keep, m);
            Line(0, "}");
        }

        // Whether a message by the name in `type`, or in a class between it and `owner`, is run in place of `owner`'s
        bool HidesMessage(INamedTypeSymbol type, INamedTypeSymbol owner, string message)
        {
            for (var c = type; c != null && !Same(c, owner); c = c.BaseType)
            {
                var own = c.GetMembers(message).OfType<IMethodSymbol>().FirstOrDefault(x => !x.IsStatic && x.Parameters.Length == 0);
                if (own == null)
                    continue;
                bool calls = own.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().Any(s => s.Under<InvocationExpressionSyntax>().Any(i =>
                    i.Expression is MemberAccessExpressionSyntax { Expression: BaseExpressionSyntax } based && based.Name.Identifier.ValueText == message));
                if (!calls)
                    return true;
            }
            return false;
        }
    }
}
