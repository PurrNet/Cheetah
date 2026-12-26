// A GameObject parameter that every call the simulation runs hands an entity to is that entity, for its turns and its
// reads of whether it is on.
// A parameter is the entity already where its method asks nothing of it that only Unity has
// (Identity.Objects, IsEntityValue); `SetActive`, `activeSelf` and `activeInHierarchy` were such asks, so a pool's
// `Return(GameObject obj) { if (!obj.activeSelf) return; obj.SetActive(false); ... }` kept `obj` Unity's own, its read
// refused and its turn a shown line. Decided from the callers, as a prefab field is from what is made of it: where
// every call of the method in a method the simulation runs hands an entity (what `Instantiate` of a prefab the
// simulation keeps made, an identity's `gameObject`, a field or a list the simulation keeps, `null`), those three are
// the simulation's; where one hands Unity's own object, the parameter is Unity's as before and what is refused names
// that call.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Per parameter: the first call the simulation runs that hands it Unity's own object, or that can't be seen to
        // hand it anything (the method named as a value, a virtual or an interface's method); null where every call
        // hands an entity.
        readonly Dictionary<IParameterSymbol, SyntaxNode> handedUnitys = new Dictionary<IParameterSymbol, SyntaxNode>(SymbolEqualityComparer.Default);

        // A use of a GameObject parameter that is a turn or a read of whether it is on, where every call hands an
        // entity: no ask of Unity's (AskedOfUnity's hook).
        bool HandedTurn(ISymbol symbol, IdentifierNameSyntax name, CachedModel m) =>
            symbol is IParameterSymbol parameter && IsEntityObject(parameter.Type) && parameter.Type.Name == "GameObject"
            && AskedActive(name, m) && UnitysCall(parameter) == null;

        // Whether what is asked of a value is a turn or whether it is on: `obj.SetActive(false)`, `obj?.SetActive(false)`
        static bool AskedActive(ExpressionSyntax value, CachedModel m) =>
            Up(value) switch
            {
                MemberAccessExpressionSyntax access when Strip(access.Expression) == value => IsActiveMember(m.GetSymbolInfo(access).Symbol),
                ConditionalAccessExpressionSyntax maybe when Strip(maybe.Expression) == value && First(maybe.WhenNotNull) is MemberBindingExpressionSyntax binding
                    => IsActiveMember(m.GetSymbolInfo(binding).Symbol),
                _ => false,
            };

        SyntaxNode UnitysCall(IParameterSymbol parameter)
        {
            parameter = parameter.OriginalDefinition;
            if (handedUnitys.TryGetValue(parameter, out var known))
                return known;
            // Which methods the simulation runs is worked out once; asked while that is being worked out, the parameter
            // is Unity's as it was, and nothing is kept
            if (reachedOnce == null)
            {
                if (askingReached)
                    return parameter.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
                askingReached = true;
                try { ReachedOnce(); }
                finally { askingReached = false; }
            }
            handedUnitys[parameter] = null; // (a call that hands it on to itself hands what it was handed)
            return handedUnitys[parameter] = FindUnitysCall(parameter);
        }

        bool askingReached;

        // What was decided of parameters before the GameObjects the simulation keeps were known (Objects) is decided
        // again, now they are (Actives' first line)
        void HandedAgain()
        {
            handedUnitys.Clear();
            turnsBelow.Clear(); // (Identity.Active.Helpers)
            foreach (var parameter in askedOfUnity.Keys.OfType<IParameterSymbol>().ToList())
                askedOfUnity.Remove(parameter);
        }

        SyntaxNode FindUnitysCall(IParameterSymbol parameter)
        {
            // A lambda's: what it is handed is each element of what it is called on, where that is seen
            if (parameter.ContainingSymbol is IMethodSymbol lambda && lambda.MethodKind == MethodKind.AnonymousFunction)
                return ElementsHanded(lambda, parameter) ? null : parameter.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (!(parameter.ContainingSymbol is IMethodSymbol method) || method.MethodKind != MethodKind.Ordinary)
                return parameter.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            // Which body a call runs is the object's: what its callers hand isn't known where one is written
            if (method.IsVirtual || method.IsOverride || method.IsAbstract || method.ExplicitInterfaceImplementations.Length > 0
                || method.ContainingType.AllInterfaces.SelectMany(i => i.GetMembers(method.Name)).Any(member => Same(method.ContainingType.FindImplementationForInterfaceMember(member), method)))
                return method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            var reached = ReachedOnce();
            foreach (var m in GameTreesOf(method).Select(ModelOf))
            {
                foreach (var name in m.Named(method.Name))
                {
                    // Only the calls the simulation runs: plain C#'s run the method's C# on Unity's side
                    var within = name.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
                    if (within == null || !(m.GetDeclaredSymbol(within) is IMethodSymbol caller) || !reached.Contains(caller.OriginalDefinition))
                        continue;
                    if (!(m.GetSymbolInfo(name).Symbol is IMethodSymbol named) || !Same((named.ReducedFrom ?? named).OriginalDefinition, method.OriginalDefinition))
                        continue;
                    // `pool.Return(obj)`, `pool?.Return(obj)`, `Return(obj)`
                    var called = name.Parent is MemberAccessExpressionSyntax access && access.Name == name || name.Parent is MemberBindingExpressionSyntax ? (ExpressionSyntax)name.Parent : name;
                    if (!(called.Parent is InvocationExpressionSyntax call) || call.Expression != called)
                        return name; // the method as a value: what it is handed isn't seen
                    var given = HandedValue(call, named, parameter);
                    if (given != null && !IsNull(given) && !IsEntityValue(given, m))
                        return call;
                }
            }
            return null;
        }

        // Whether a lambda's parameter is handed each element of a list of objects the simulation keeps, as a `foreach`
        // over it is (Identity.Objects, IsEntityValue): a list's own `ForEach` or search, or a LINQ chain's step or end
        // (Linq, IsChainLambda), on that list or on steps over it that only pick or order its elements
        // (`pool.ForEach(o => o.SetActive(false))`, `pool.Count(o => o.activeSelf)`, `pool.Where(o => !o.activeSelf)`);
        // `Zip`'s and `Join`'s, each of the list it comes from (`pool.Zip(shots, (o, s) => o.activeSelf)`)
        bool ElementsHanded(IMethodSymbol lambda, IParameterSymbol parameter)
        {
            var syntax = lambda.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (syntax == null || !(syntax.Parent is ArgumentSyntax argument) || !(argument.Parent?.Parent is InvocationExpressionSyntax call))
                return false;
            var m = ModelOf(syntax.SyntaxTree);
            if (!IsChainLambda(lambda, m) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !(call.Expression is MemberAccessExpressionSyntax on)
                || !(HandedFrom(method, call, on, argument, lambda, parameter) is ExpressionSyntax from))
                return false;
            var source = Picked(from, m);
            return IsEntityValue(source, m) && Same(ElementOf(m.GetTypeInfo(source).Type), parameter.Type);
        }

        // The sequence whose elements a chain's lambda's parameter is handed: what the call is on, for a lambda of one
        // parameter; for `Zip(second, (x, y) => ...)`, x what the call is on and y `second`; for `Join(inner, outerKey,
        // innerKey, result)`, the outer key's what the call is on, the inner key's `inner`, and the result's each of
        // them in turn (`GroupJoin`'s second is a group). None for `Aggregate`'s (its first is what it gathers), a lambda
        // of an element and its index, or arguments by name.
        static ExpressionSyntax HandedFrom(IMethodSymbol method, InvocationExpressionSyntax call, MemberAccessExpressionSyntax on, ArgumentSyntax argument,
                                           IMethodSymbol lambda, IParameterSymbol parameter)
        {
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Any(a => a.NameColon != null))
                return null;
            int at = arguments.IndexOf(argument), of = parameter.Ordinal;
            switch (method.Name)
            {
                case "Aggregate":
                    return null;
                case "Zip":
                    return arguments.Count == 2 && at == 1 && lambda.Parameters.Length == 2 ? (of == 0 ? on.Expression : arguments[0].Expression) : null;
                case "Join":
                case "GroupJoin":
                    if (arguments.Count != 4)
                        return null;
                    if (at == 1 || at == 2)
                        return lambda.Parameters.Length == 1 ? (at == 1 ? on.Expression : arguments[0].Expression) : null;
                    return at == 3 && lambda.Parameters.Length == 2 ? (of == 0 ? on.Expression : method.Name == "Join" ? arguments[0].Expression : null) : null;
                default:
                    return lambda.Parameters.Length == 1 ? on.Expression : null;
            }
        }

        // What steps that only pick or order elements are over: `pool` of `pool.Where(...).OrderBy(...)`
        static ExpressionSyntax Picked(ExpressionSyntax source, CachedModel m)
        {
            source = Strip(source);
            while (source is InvocationExpressionSyntax step && m.GetSymbolInfo(step).Symbol is IMethodSymbol picks && IsLinq(picks) && picks.ReducedFrom != null
                   && PicksElements.Contains(picks.Name) && step.Expression is MemberAccessExpressionSyntax over)
                source = Strip(over.Expression);
            return source;
        }

        // Whether a call over a list of entities gives some of them, as the list's own elements are: a search that gives
        // one (`pool.Find(o => !o.activeSelf)`, `pool.Where(...).FirstOrDefault()`: a list's `Find` or `FindLast`, or a
        // LINQ chain's end that gives an element, or none, `default`, the `null` it tests for), or a step that only picks
        // or orders them (`pool.Where(o => o.activeSelf)`, what the chain's next step goes through)
        bool FoundElement(InvocationExpressionSyntax call, IMethodSymbol method, CachedModel m)
        {
            if (!(call.Expression is MemberAccessExpressionSyntax on))
                return false;
            bool step = IsLinq(method) && method.ReducedFrom != null && PicksElements.Contains(method.Name);
            if (!step && !(IsCollection(method.ContainingType, "List") && method.Name is "Find" or "FindLast"
                           || IsLinq(method) && method.ReducedFrom != null && method.Name is "First" or "FirstOrDefault" or "Last" or "LastOrDefault" or "Single" or "SingleOrDefault" or "ElementAt" or "ElementAtOrDefault"))
                return false;
            var source = Picked(on.Expression, m);
            return Same(ElementOf(m.GetTypeInfo(source).Type), step ? ElementOf(method.ReturnType) : method.ReturnType) && IsEntityValue(source, m);
        }

        // LINQ's steps whose elements are their source's (`Cast` and `OfType` of the type the list holds: the checks above
        // hold the element's type to the source's, and Linq.Many refuses either to another)
        static readonly HashSet<string> PicksElements = new HashSet<string>
        {
            "Where", "OrderBy", "OrderByDescending", "ThenBy", "ThenByDescending", "Take", "Skip", "TakeWhile", "SkipWhile", "Distinct", "Reverse", "AsEnumerable",
            "Cast", "OfType",
        };

        // The value a call hands the parameter: by its name, or in its place; null where the parameter's default is used.
        // An extension method called on its first (`obj.Hide()`) is handed what it is called on, and the rest one along.
        static ExpressionSyntax HandedValue(InvocationExpressionSyntax call, IMethodSymbol called, IParameterSymbol parameter)
        {
            bool extended = called.ReducedFrom != null;
            if (extended && parameter.Ordinal == 0)
                return ReceiverOf(call);
            var arguments = call.ArgumentList.Arguments;
            foreach (var argument in arguments)
                if (argument.NameColon?.Name.Identifier.ValueText == parameter.Name)
                    return argument.Expression;
            int at = extended ? parameter.Ordinal - 1 : parameter.Ordinal;
            return at < arguments.Count && arguments.Take(at + 1).All(a => a.NameColon == null) ? arguments[at].Expression : null;
        }

        // What a refusal of a turn or a read of a GameObject parameter adds, where a call keeps it Unity's own: that call.
        // Empty for anything else.
        string HandedUnitysWords(ExpressionSyntax receiver, CachedModel m)
        {
            if (!(m.GetSymbolInfo(Strip(receiver)).Symbol is IParameterSymbol parameter) || !IsEntityObject(parameter.Type) || parameter.Type.Name != "GameObject"
                || !(UnitysCall(parameter) is SyntaxNode call))
                return "";
            string method = parameter.ContainingSymbol.Name, at = Located(call);
            if (parameter.ContainingSymbol is IMethodSymbol lambda && lambda.MethodKind == MethodKind.AnonymousFunction)
                return $". `{parameter.Name}` is a Unity object here, because what this lambda receives isn't known. Use it on a simulated list or array, like `objects.ForEach({parameter.Name} => ...)`";
            if (call is MethodDeclarationSyntax)
                return $". `{parameter.Name}` is a Unity object here, because `{method}` is virtual or part of an interface. Make `{method}` a plain method of its class, and pass it an entity";
            if (!(call is InvocationExpressionSyntax))
                return $". `{parameter.Name}` is a Unity object here, because `{method}` is used as a value at {at}. Call it there instead: `{method}(...)`";
            return $". `{parameter.Name}` is a Unity object here, because {at} passes one (`{call}`). Pass a simulated object instead, such as an identity's `gameObject`";
        }

        // `File.cs line 12`
        static string Located(SyntaxNode node)
        {
            var span = node.GetLocation().GetLineSpan();
            return $"{System.IO.Path.GetFileName(span.Path)} line {span.StartLinePosition.Line + 1}";
        }
    }
}
