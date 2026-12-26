// `SetActive` of a simulated object in plain C# (`void Update() { lamp.gameObject.SetActive(false); }`, a method no
// simulated code calls): it turns Unity's object on this machine, and the match's stays as it was, so the runner turns
// it back (PurrRunner.Active). It compiles and runs, and looks like a bug: a warning says so (PCS0944), at the
// `SetActive`, or at the call that hands the object to a method that turns it (Identity.Active.Helpers).
//
// Said only where the object is surely the match's. Silent: a prefab, and a copy plain C# made of one, which are in no
// match; a local that may be one of several objects; code of the editor's, and a method only such code calls, or only
// marked methods, whose own rules say it (Identity.Views).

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
        // The names of the game's methods that may turn an object they are handed: one that says `SetActive`, or calls
        // one that may. By their text alone, so few calls of plain C# are bound.
        HashSet<string> turnNames;

        HashSet<string> TurnNames()
        {
            if (turnNames != null)
                return turnNames;
            turnNames = new HashSet<string>(StringComparer.Ordinal);
            if (!GameTrees(TurnsActive).Any())
                return turnNames;
            var calls = new List<KeyValuePair<string, HashSet<string>>>();
            foreach (var tree in GameTrees())
                foreach (var method in tree.All<MethodDeclarationSyntax>())
                    if (method.ParameterList.Parameters.Any(p => p.Type != null && !(p.Type is PredefinedTypeSyntax)))
                        calls.Add(new KeyValuePair<string, HashSet<string>>(method.Identifier.ValueText,
                            new HashSet<string>(method.Under<InvocationExpressionSyntax>().Select(CalledName).Where(name => name != null), StringComparer.Ordinal)));
            for (bool more = true; more;)
            {
                more = false;
                foreach (var method in calls)
                    if (!turnNames.Contains(method.Key) && (method.Value.Contains(TurnsActive) || method.Value.Overlaps(turnNames)))
                        more |= turnNames.Add(method.Key);
            }
            return turnNames;
        }

        void PlainTurns(SyntaxNode body, CachedModel m, IMethodSymbol method)
        {
            if (IsGodotHost || MovedToPlain(method) || IsCalledView(method))
                return;
            bool? quiet = null;
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                string called = CalledName(call);
                TurnFound below = null;
                if (called == TurnsActive)
                {
                    if (!IsActiveMember(m.GetSymbolInfo(call).Symbol) || !(ReceiverOf(call) is ExpressionSyntax turned)
                        || !TurnedObject(turned, m, NoneTurned, out _, out _) || MayBeApart(turned, m))
                        continue;
                }
                else
                {
                    if (called == null || !TurnNames().Contains(called) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol helper))
                        continue;
                    below = TurnBelow(call, m);
                    // A method the simulation runs too is said as one (PlainCalls), and a turn of an object the method
                    // has itself (`gameObject`, a `Lamp` it is handed) at its own line
                    if (below == null || !(below.At is InvocationExpressionSyntax at) || lowered.Contains(below.In) || lowered.Contains((helper.ReducedFrom ?? helper).OriginalDefinition)
                        || TurnedObject(ReceiverOf(at), below.Model, NoneTurned, out _, out _))
                        continue;
                    if ((helper.ReducedFrom ?? helper).Parameters.Select(p => HandedValue(call, helper, p)).Any(given => given != null && TurnedObject(given, m, NoneTurned, out _, out _) && MayBeApart(given, m)))
                        continue;
                }
                if ((quiet ??= QuietTurns(body, method, new HashSet<ISymbol>(SymbolEqualityComparer.Default))) || LeftOutOfRelease(call))
                    continue;
                var whole = (SyntaxNode)call.Ancestors().OfType<ConditionalAccessExpressionSyntax>().LastOrDefault(maybe => body.Span.Contains(maybe.Span) && maybe.WhenNotNull.Span.Contains(call.Span)
                    && maybe.WhenNotNull.Span.End == call.Span.End) ?? call;
                // The runner turns an object back only in a game whose simulated code turns some
                Report(call, "PCS0944", $"`{Brief(whole)}` turns a simulated object on or off{(below == null ? "" : $" (`{below.Written}`)")} on this machine only"
                    + (switchable ? ", until the match next updates it" : "")
                    + ". Call it from a [Simulate], [On<T>] or [Command] method, or use an object that only shows (`public GameObject panel;`).");
            }
        }

        // ---- Objects that may be in no match ----

        // Whether what a value names may be a prefab, or a copy plain C# made (`ghost = Instantiate(lampPrefab)`), which
        // the match has no part in: followed through locals, fields, lists and what calls hand a parameter
        bool MayBeApart(ExpressionSyntax e, CachedModel m) => MayBeApart(e, m, new HashSet<ISymbol>(SymbolEqualityComparer.Default));

        bool MayBeApart(ExpressionSyntax e, CachedModel m, HashSet<ISymbol> seen)
        {
            if (e == null)
                return false;
            e = Strip(e);
            if (IsPrefabValue(e, m))
                return true;
            switch (e)
            {
                case CastExpressionSyntax cast:
                    return MayBeApart(cast.Expression, m, seen);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression):
                    return MayBeApart(b.Left, m, seen);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression):
                    return MayBeApart(b.Left, m, seen) || MayBeApart(b.Right, m, seen);
                case ConditionalExpressionSyntax either:
                    return MayBeApart(either.WhenTrue, m, seen) || MayBeApart(either.WhenFalse, m, seen);
                case ConditionalAccessExpressionSyntax maybe:
                    return MayBeApart(maybe.Expression, m, seen) || MayBeApart(LastAsked(maybe).WhenNotNull, m, seen);
                case AssignmentExpressionSyntax set:
                    return MayBeApart(set.Right, m, seen);
                case ElementAccessExpressionSyntax element:
                    return MayBeApart(element.Expression, m, seen);
                case ElementBindingExpressionSyntax binding:
                    return MayBeApart(AskedOf(binding), m, seen);
                case InitializerExpressionSyntax list:
                    return list.Expressions.Any(given => MayBeApart(given, m, seen));
                case BaseObjectCreationExpressionSyntax made:
                    return MayBeApart(made.Initializer, m, seen) || made.ArgumentList?.Arguments.Any(a => MayBeApart(a.Expression, m, seen)) == true;
                case ArrayCreationExpressionSyntax made:
                    return MayBeApart(made.Initializer, m, seen);
                case ImplicitArrayCreationExpressionSyntax made:
                    return MayBeApart(made.Initializer, m, seen);
            }
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is IMethodSymbol called)
            {
                if (IsMaking(called))
                    return true;
                called = (called.ReducedFrom ?? called).OriginalDefinition;
                // What a method of the game's plain C# gives, and what one is asked of (`ghost.GetComponent<Lamp>()`, `ghosts.Pop()`)
                if (e is InvocationExpressionSyntax && called.DeclaringSyntaxReferences.Length > 0 && !lowered.Contains(called) && seen.Add(called))
                    foreach (var syntax in called.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>())
                        if (MayBeApart(syntax.ExpressionBody?.Expression, ModelOf(syntax.SyntaxTree), seen)
                            || syntax.Under<ReturnStatementSyntax>().Any(back => MayBeApart(back.Expression, ModelOf(syntax.SyntaxTree), seen)))
                            return true;
            }
            else if (symbol is ILocalSymbol || symbol is IParameterSymbol || symbol is IFieldSymbol || symbol is IPropertySymbol)
            {
                symbol = symbol.OriginalDefinition;
                if (symbol.DeclaringSyntaxReferences.Length > 0 && seen.Add(symbol) && GivenApart(symbol, seen))
                    return true;
            }
            // (An own member, a type's static, and a value have none)
            return ReceiverOf(e) is ExpressionSyntax of && !(of is ThisExpressionSyntax) && !(of is BaseExpressionSyntax) && !(m.GetSymbolInfo(of).Symbol is INamespaceOrTypeSymbol)
                && MayBeApart(of, m, seen);
        }

        // ...of a local, a parameter, a field or a property: what plain C# gives it, or puts in the list it is
        bool GivenApart(ISymbol symbol, HashSet<ISymbol> seen)
        {
            foreach (var declared in symbol.DeclaringSyntaxReferences.Select(r => r.GetSyntax()))
            {
                var at = ModelOf(declared.SyntaxTree);
                switch (declared)
                {
                    case VariableDeclaratorSyntax made when MayBeApart(made.Initializer?.Value, at, seen):
                    case ForEachStatementSyntax loop when MayBeApart(loop.Expression, at, seen):
                    case PropertyDeclarationSyntax shown when MayBeApart(shown.Initializer?.Value, at, seen) || MayBeApart(shown.ExpressionBody?.Expression, at, seen)
                        || shown.Under<ReturnStatementSyntax>().Any(back => MayBeApart(back.Expression, at, seen))
                        || shown.Under<ArrowExpressionClauseSyntax>().Any(back => MayBeApart(back.Expression, at, seen)):
                        return true;
                    // `if (made is Lamp ghost)`, `made.TryGetComponent(out Lamp ghost)`
                    case SingleVariableDesignationSyntax named:
                        if (named.Ancestors().OfType<IsPatternExpressionSyntax>().FirstOrDefault(test => test.Pattern.Span.Contains(named.Span)) is IsPatternExpressionSyntax asked
                                ? MayBeApart(asked.Expression, at, seen)
                                : named.Ancestors().OfType<ArgumentSyntax>().FirstOrDefault()?.Parent?.Parent is InvocationExpressionSyntax gives && MayBeApart(gives, at, seen))
                            return true;
                        break;
                    // A lambda's, handed what it is called on (`ghosts.ForEach(g => ...)`)
                    case ParameterSyntax given when given.FirstAncestorOrSelf<AnonymousFunctionExpressionSyntax>() is AnonymousFunctionExpressionSyntax lambda:
                        if (lambda.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax each && MayBeApart(ReceiverOf(each), at, seen))
                            return true;
                        break;
                }
            }
            // A method's parameter: what the calls hand it
            if (symbol is IParameterSymbol parameter)
                return parameter.ContainingSymbol is IMethodSymbol method && method.MethodKind == MethodKind.Ordinary && UsesOf(method).Any(use =>
                    (use.Key.Parent is MemberBindingExpressionSyntax maybe ? maybe.Parent as InvocationExpressionSyntax : CallOf(use.Key)) is InvocationExpressionSyntax call && use.Value.GetSymbolInfo(call).Symbol is IMethodSymbol called
                    && HandedValue(call, called, parameter) is ExpressionSyntax given && MayBeApart(given, use.Value, seen));
            foreach (var use in UsesOf(symbol))
            {
                var place = (ExpressionSyntax)use.Key;
                if (place.Parent is MemberAccessExpressionSyntax through && through.Name == place || place.Parent is MemberBindingExpressionSyntax)
                    place = (ExpressionSyntax)place.Parent;
                // `Instantiate(lampPrefab)`: a prefab, or a copy of one that this machine shows
                if (place.Parent is ArgumentSyntax copied && copied.Parent?.Parent is InvocationExpressionSyntax makes && makes.ArgumentList.Arguments[0] == copied
                    && use.Value.GetSymbolInfo(makes).Symbol is IMethodSymbol making && IsMaking(making))
                    return true;
                // `ghosts[i] = made`
                if (place.Parent is ElementAccessExpressionSyntax element && element.Expression == place)
                    place = element;
                if (place.Parent is AssignmentExpressionSyntax set && set.Left == place)
                {
                    if (RunHere(set, use.Value) && (MayBeApart(set.Right, use.Value, seen) || symbol is ILocalSymbol local && !IsIdentity(local.Type) && !IsNull(set.Right)
                            && !TurnedObject(set.Right, use.Value, NoneTurned, out _, out _))) // (one of several objects)
                        return true;
                }
                // `ghosts.Add(made)`
                else if (place.Parent is MemberAccessExpressionSyntax asked && asked.Expression == place && asked.Parent is InvocationExpressionSyntax puts && puts.Expression == asked)
                {
                    if (RunHere(puts, use.Value) && !(use.Value.GetSymbolInfo(puts).Symbol?.ContainingType is INamedTypeSymbol type && IsIdentity(type))
                        && puts.ArgumentList.Arguments.Any(a => !(a.Expression is AnonymousFunctionExpressionSyntax) && MayBeApart(a.Expression, use.Value, seen)))
                        return true;
                }
            }
            return false;
        }

        // Whether a line is plain C#'s: what the simulation's code makes is in the match
        bool RunHere(SyntaxNode at, CachedModel m) =>
            !(at.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax within && m.GetDeclaredSymbol(within) is IMethodSymbol method && lowered.Contains(method));

        // Each place the game's code names a symbol, with its file's model
        IEnumerable<KeyValuePair<SimpleNameSyntax, CachedModel>> UsesOf(ISymbol symbol)
        {
            foreach (var tree in symbol is ILocalSymbol ? symbol.DeclaringSyntaxReferences.Select(r => r.SyntaxTree) : GameTrees(symbol.Name))
            {
                var m = ModelOf(tree);
                foreach (var name in m.Named(symbol.Name))
                    if (Same(Definition(m.GetSymbolInfo(name).Symbol), symbol))
                        yield return new KeyValuePair<SimpleNameSyntax, CachedModel>(name, m);
            }
        }

        // ---- Code that isn't the running game's ----

        // Whether nothing is said of a body's turns: it is the editor's, or all that calls it is, or is marked
        bool QuietTurns(SyntaxNode body, IMethodSymbol method, HashSet<ISymbol> seen)
        {
            if (EditorsOwn(body, method))
                return true;
            // What else may call it isn't seen: Unity, by its name, or a call of what it overrides or implements
            if (method.MethodKind != MethodKind.Ordinary || method.IsVirtual || method.IsOverride || method.IsAbstract || UnityMessages.Contains(method.Name)
                || method.ContainingType.AllInterfaces.SelectMany(i => i.GetMembers(method.Name)).Any(member => Same(method.ContainingType.FindImplementationForInterfaceMember(member), method))
                || !seen.Add(method.OriginalDefinition))
                return false;
            bool any = false;
            foreach (var use in UsesOf(method.OriginalDefinition))
            {
                var within = use.Key.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
                if (within == null || !(use.Value.GetDeclaredSymbol(within) is IMethodSymbol caller))
                    return false;
                if (Same(caller, method))
                    continue; // (calls itself)
                if (!(lowered.Contains(caller) || Entries.Any(k => Has(caller, k)) || IsCalledView(caller) || LeftOutOfRelease(use.Key) || QuietTurns(within, caller, seen)))
                    return false;
                any = true;
            }
            return any;
        }

        // Code Unity's editor runs with no match: its authoring messages, a menu's method, a class of UnityEditor's kinds,
        // a file of an `Editor` folder, and what asks whether the game is playing, which may be for when it isn't
        static bool EditorsOwn(SyntaxNode body, IMethodSymbol method)
        {
            if (IsAuthoringMessage(method.Name) || method.Name is "OnDrawGizmos" or "OnDrawGizmosSelected"
                || method.GetAttributes().Any(a => IsEditors(a.AttributeClass) || a.AttributeClass?.Name == "ContextMenu" && IsUnity(a.AttributeClass))
                || (body.SyntaxTree.FilePath ?? "").Replace('\\', '/').IndexOf("/Editor/", StringComparison.OrdinalIgnoreCase) >= 0
                || body.Under<IdentifierNameSyntax>().Any(name => name.Identifier.ValueText == "isPlaying" && name.Parent is MemberAccessExpressionSyntax of && LastName(of.Expression) is "Application" or "EditorApplication"))
                return true;
            for (var type = method.ContainingType; type != null; type = type.ContainingType)
            {
                if (type.GetAttributes().Any(a => IsEditors(a.AttributeClass)))
                    return true;
                for (var above = type; above != null; above = above.BaseType)
                    if (IsEditors(above))
                        return true;
            }
            return false;
        }

        static bool IsEditors(INamedTypeSymbol type)
        {
            var space = type?.ContainingNamespace;
            while (space != null && !space.IsGlobalNamespace && space.ContainingNamespace?.IsGlobalNamespace == false)
                space = space.ContainingNamespace;
            return space?.Name == "UnityEditor";
        }
    }
}
