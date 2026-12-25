// An object made and turned off at once: a pool that
// fills itself makes each object and turns it off on the line after, `var made = Instantiate(shotPrefab);
// made.SetActive(false);`, and sets it and keeps it on the lines after that.
//
// Unity sends the object its `Awake` and `OnEnable` as it is made, and its `OnDisable` as it is turned off; its `Start`
// waits until it is first on. So here: the turn is among the lines that set what the object is made with (Identity.
// Entities, SpawnSets), which go on past it, and is written right after the making call, where the object is on when
// its spawn's handlers run (they run before the turn, as the turn's Add is later in the queue); and the object is
// made with UnityEngine.Unstarted, which holds back its `Start` until a turn on sends it, as one never woken is.
//
// Nothing of it is written where the code turns nothing off: a game that doesn't lowers to the text it had.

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
        // An object made off at once whose `Start` hasn't been sent: it is sent as the object is first on
        const string UnstartedComponent = "UnityEngine.Unstarted";

        // The turns off among a making call's lines, by the call: found as the study reads the lines (Identity.
        // References, Makes), before anything is written, and again as they are written
        readonly Dictionary<SyntaxNode, List<StatementSyntax>> madeTurnsOff = new Dictionary<SyntaxNode, List<StatementSyntax>>();

        // ...and the making calls whose object is turned off further on in the same lines, surely, before anything could
        // turn it on or leave them (`var b = Instantiate(p); pool.Add(b); b.SetActive(false);`): the turn is written
        // where it is, and the object is made with Unstarted as one turned off at once is
        readonly HashSet<SyntaxNode> madeOffLater = new HashSet<SyntaxNode>();

        bool? startsHeard;

        // Whether an object made off at once has its `Start` held back: where the game makes one, and a `Start` hears it
        // ...or where a turn off goes down to objects under it, which can be off as their Start comes (Identity.Active.Children)
        bool HoldsStarts => (madeTurnsOff.Count > 0 || madeOffLater.Count > 0 || ChildrenHoldStarts) && (startsHeard ?? (startsHeard = MessagesHeard("Start")).Value);

        bool MadeOff(SyntaxNode spawn) => madeTurnsOff.ContainsKey(spawn) || madeOffLater.Contains(spawn);

        // Whether what what Identity.Entities' SpawnSets reads after a making call is `x.SetActive(false);` of the new
        // object (`names`: the new object, by its own name or a name for one of its components; through `gameObject`
        // too). Kept, for the lines to go on past it.
        bool MadeTurnedOff(StatementSyntax statement, InvocationExpressionSyntax spawn, Func<ExpressionSyntax, bool> names)
        {
            if (!(statement is ExpressionStatementSyntax line) || !(Strip(line.Expression) is InvocationExpressionSyntax call) || !(call.Expression is MemberAccessExpressionSyntax access)
                || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.Name != "SetActive" || !IsActiveMember(method)
                || call.ArgumentList.Arguments.Count != 1 || !Strip(call.ArgumentList.Arguments[0].Expression).IsKind(SyntaxKind.FalseLiteralExpression))
                return false;
            var of = Strip(access.Expression);
            if (of is MemberAccessExpressionSyntax its && its.Name.Identifier.ValueText == "gameObject")
                of = Strip(its.Expression);
            if (!names(of))
                return false;
            if (!madeTurnsOff.TryGetValue(spawn, out var turns))
                madeTurnsOff[spawn] = turns = new List<StatementSyntax>();
            if (!turns.Contains(statement))
                turns.Add(statement);
            return true;
        }

        // The lines after those SpawnSets read (from `at`), in the same block: an object turned off there, by a statement
        // of its own (`b.SetActive(false);`), where nothing before it in those lines can leave them (a `return`, a
        // `break`, a `continue`, a `throw`, a `yield`, a `goto`), name the object other than to read it (handed to a
        // call that turns it on is the case), or give its name another object, is turned off as the lines run whatever
        // they do: it is made with Unstarted. A line before it that names the object only to keep it (`pool.Add(b);`)
        // or set it goes on.
        void MadeTurnedOffLater(IReadOnlyList<StatementSyntax> statements, int at, InvocationExpressionSyntax spawn, Func<ExpressionSyntax, bool> names)
        {
            if (madeTurnsOff.ContainsKey(spawn))
                return;
            for (int i = at; i < statements.Count; i++)
            {
                var statement = statements[i];
                if (IsTurnOffOf(statement, names))
                {
                    madeOffLater.Add(spawn);
                    return;
                }
                if (statement.DescendantNodesAndSelf().Any(n => n is ReturnStatementSyntax || n is BreakStatementSyntax || n is ContinueStatementSyntax || n is ThrowStatementSyntax
                        || n is ThrowExpressionSyntax || n is YieldStatementSyntax || n is GotoStatementSyntax || n is LocalFunctionStatementSyntax))
                    return;
                foreach (var name in statement.Under<ExpressionSyntax>().Where(names))
                    if (!KeptOrSet(name))
                        return;
            }
        }

        // `x.SetActive(false);` (through `gameObject` too) of what `names` names
        bool IsTurnOffOf(StatementSyntax statement, Func<ExpressionSyntax, bool> names)
        {
            if (!(statement is ExpressionStatementSyntax line) || !(Strip(line.Expression) is InvocationExpressionSyntax call) || !(call.Expression is MemberAccessExpressionSyntax access)
                || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.Name != "SetActive" || !IsActiveMember(method)
                || call.ArgumentList.Arguments.Count != 1 || !Strip(call.ArgumentList.Arguments[0].Expression).IsKind(SyntaxKind.FalseLiteralExpression))
                return false;
            var of = Strip(access.Expression);
            if (of is MemberAccessExpressionSyntax its && its.Name.Identifier.ValueText == "gameObject")
                of = Strip(its.Expression);
            return names(of);
        }

        // A naming of the new object that can't turn it on or rename it: an argument of a collection's `Add` or `Insert`
        // (kept in a list), or the receiver of a field's set (`b.speed = 2;`, `shot.speed = 2;`)
        bool KeptOrSet(ExpressionSyntax name)
        {
            var up = Up(name);
            if (up is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol keep
                && (keep.Name == "Add" || keep.Name == "Insert" || keep.Name == "Enqueue" || keep.Name == "Push") && keep.ContainingType?.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic")
                return true;
            return up is MemberAccessExpressionSyntax member && Strip(member.Expression) == name && member.Parent is AssignmentExpressionSyntax set && set.Left == member
                && model.GetSymbolInfo(member).Symbol is IFieldSymbol;
        }

        // Whether a name the making call's lines give (the new object's, or one of its components') is what a turn
        // among them is of: the name is kept then, for the turn written after it (Identity.Entities, Made)
        bool NamedByMadeTurns(InvocationExpressionSyntax spawn, ISymbol name) =>
            name != null && madeTurnsOff.TryGetValue(spawn, out var turns)
            && turns.Any(turn => turn.Under<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == name.Name && Same(model.GetSymbolInfo(id).Symbol, name)));

        // ...and the turns, written right after the making call and the names kept for them
        void WriteMadeTurns(InvocationExpressionSyntax spawn, int depth)
        {
            if (!madeTurnsOff.TryGetValue(spawn, out var turns))
                return;
            foreach (var turn in turns)
            {
                From(turn);
                Statement(turn, depth);
            }
        }

        // What an object made off at once is made with beside what the call gives: UnityEngine.Unstarted, where a
        // `Start` would hear it (Identity.Prefabs, PrefabSpawn)
        IEnumerable<string> MadeOffParts(InvocationExpressionSyntax call) =>
            HoldsStarts && MadeOff(call) ? new[] { UnstartedComponent } : Enumerable.Empty<string>();

        // ...and a Spawn of components that makes one (Identity.Code, IdentityCall): the call as it is written, with it
        string MadeOffSpawn(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!HoldsStarts || !MadeOff(call) || TakesPrefab(call, method))
                return null;
            string arguments = Arguments(call);
            return Callee(call, method) + "(" + arguments + (arguments.Length > 0 ? ", " : "") + UnstartedComponent + ")";
        }

        // The test of whether a turn on sends an object its `Start`: never woken, or made off at once (Identity.Active,
        // ActiveStarts)
        string NeverStarted(string world) =>
            world + ".Has<" + UnawokenComponent + ">(this)" + (HoldsStarts ? " || " + world + ".Has<" + UnstartedComponent + ">(this)" : "");

        // Whether what a making call made, kept in a local, is asked what only Unity has (Identity.Prefabs,
        // PrefabSpawn: an effect then). Turning it off or on, or asking whether it is, isn't (MadeTurned).
        bool MadeAskedOfUnity(ILocalSymbol kept)
        {
            var within = kept.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax().Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault();
            if (within == null)
                return false;
            var m = ModelOf(within.SyntaxTree);
            foreach (var name in within.Under<IdentifierNameSyntax>())
                if (name.Identifier.ValueText == kept.Name && Same(m.GetSymbolInfo(name).Symbol, kept) && UnitysUse(name, m) && !MadeTurned(name, m))
                    return true;
            return false;
        }

        // Whether what a making call made (`value`: the local that keeps it, or the call itself) is turned off or on
        // there, or asked whether it is: `made.SetActive(false)`, `made.activeSelf`, through `gameObject` too
        // (`shot.gameObject.SetActive(false)`). The entity made from a prefab the simulation keeps answers those
        // (Identity.Active), as any other entity does, so they make what is made no effect: the one test PrefabSpawn's
        // (MadeAskedOfUnity) and the effects' study (Identity.Effects, UnityAlone: what is turned is a spawn's, never
        // an effect's nor a line the Inspector decides) both ask.
        bool MadeTurned(ExpressionSyntax value, CachedModel m)
        {
            ExpressionSyntax at = value;
            if (Up(at) is MemberAccessExpressionSyntax its && Strip(its.Expression) == at && its.Name.Identifier.ValueText == "gameObject")
                at = its;
            return Up(at) is MemberAccessExpressionSyntax turned && Strip(turned.Expression) == at && IsActiveMember(m.GetSymbolInfo(turned).Symbol);
        }
    }
}
