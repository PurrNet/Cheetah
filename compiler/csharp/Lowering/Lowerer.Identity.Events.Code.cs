// Code kept in a field: `public Action onDone;` of a simulated class, `public Action<Hero> apply;` of a class of the
// game's data a simulated one keeps (`new Upgrade { apply = p => p.maxHealth += 20f }`), a `Func<int, int>`, an
// `Action` handed to a method, kept in a local or returned, set to a method or a lambda, compared with `null`, called.
//
// - **Closed at compile time.** Every method and lambda the simulation's code puts in such a place is known where it
//   is compiled. The places a value goes between (`pending = then`, `Later(Count)`, a method that returns one) are one
//   group, and each method or lambda put in any of them is a case of the group, numbered from 1 in the files' order
//   (`CodeGroups`, read from the text before the study, as the events are).
// - **A value is a subscription's struct** (`PurrHeard`: the entity the method runs for and which method it is; with
//   what a lambda takes with it, `PurrHeard_Door_onDone`, Events.Lambdas): a small number that says which, `which ==
//   0` being `null`. So it is a plain value of the match, in the snapshots, the hashes, what is sent and a recording.
// - **A call is a function of the group's** (`Door_onDone_call`): a switch over the cases, each a direct call made as
//   a raise makes it (Identity.Events, `WriteRaise`), for the entity the value was made for. One whose entity is gone,
//   or no longer has the class, isn't called, as a destroyed subscriber isn't; a `Func` gives its result's default
//   then, and where the value is `null`.
// - **A field `+=` adds to is an event's list** (Identity.Events): `List<PurrHeard>`, with `+=`, `-=`, `= M` (the list
//   is M alone), `= null` and a call that raises it.
//
// What can't be known (a delegate plain C# or another assembly makes, one kept in a list) is refused with the line to
// write.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Each place that holds code, with its group (a Subscribers whose `Single` is set)
        readonly Dictionary<ISymbol, Subscribers> coded = new Dictionary<ISymbol, Subscribers>(SymbolEqualityComparer.Default);
        readonly List<Subscribers> codeOrder = new List<Subscribers>();
        // A method or a lambda the code makes a value of a group's: the group, and the case it is
        readonly Dictionary<SyntaxNode, (Subscribers Group, IMethodSymbol Target)> codeMade = new Dictionary<SyntaxNode, (Subscribers, IMethodSymbol)>();
        // A value put in such a place whose code can't be known: why, with the line to write
        readonly Dictionary<SyntaxNode, string> codeUnknown = new Dictionary<SyntaxNode, string>();
        // ...and the places given one, whose code is refused where it's given
        readonly HashSet<ISymbol> codeGivenUnknown = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // What is subscribed to the events, then the groups of code kept in fields (Identity.Shown, `ShownParts`, and
        // Lowerer, before the study)
        void Events()
        {
            HeardEvents();
            InspectorHeard(); // ...and the Inspector's listeners, after the code's (Events.Inspector)
            CodeGroups();
        }

        // A delegate type the simulation can keep a value of: C#'s `Action` and `Func`, or one the game declares, whose
        // values are plain (no `ref`, no `out`). Unity's own (`UnityAction`) is a UnityEvent's listener.
        static bool IsCodeType(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.TypeKind == TypeKind.Delegate && named.DelegateInvokeMethod is IMethodSymbol invoke && !InUnity(named)
            && invoke.Parameters.All(p => p.RefKind == RefKind.None);

        // ---- The groups: read from the text, before the study ----

        // A field or an auto-property of a simulated class's that the simulation's code adds to with `+=`: an event's
        // list (`HeardEvents` takes it with the events)
        void CodeListsDeclared(HashSet<ISymbol> declared, HashSet<ISymbol> reached)
        {
            foreach (var tree in GameTrees())
            {
                if (IsShownTree(tree))
                    continue;
                var m = ModelOf(tree);
                foreach (var a in tree.All<AssignmentExpressionSyntax>())
                {
                    if (!a.IsKind(SyntaxKind.AddAssignmentExpression) && !a.IsKind(SyntaxKind.SubtractAssignmentExpression) || !SimulationMay(a))
                        continue;
                    var symbol = m.GetSymbolInfo(Strip(a.Left)).Symbol;
                    if (!(symbol is IFieldSymbol || symbol is IPropertySymbol p && IsAutoProperty(p)) || symbol.IsStatic || !IsIdentity(symbol.ContainingType)
                        || !IsCodeType(TypeHeld(symbol)) || !SimulationSubscribes(a, m, reached))
                        continue;
                    declared.Add(symbol.OriginalDefinition);
                }
            }
        }

        // A type whose fields may keep code: a simulated class, and a class or a struct of the game's data
        static bool KeepsCodeFields(INamedTypeSymbol type) =>
            IsIdentity(type) || IsPlainClass(type)
            || type.TypeKind == TypeKind.Struct && type.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(type) && !IsMarked(type) && !IsMarker(type);

        // A place that keeps code, as its symbol: a field or an auto-property of a simulated class or of a class or a
        // struct of the game's data, a local, a parameter of a method of the game's, a method's result. Null for anything else.
        ISymbol CodePlace(ISymbol symbol)
        {
            if (symbol == null || !IsCodeType(TypeHeld(symbol)))
                return null;
            symbol = Definition(symbol);
            switch (symbol)
            {
                case IFieldSymbol field:
                    return !field.IsStatic && !field.IsConst && KeepsCodeFields(field.ContainingType) ? field : null;
                case IPropertySymbol property:
                    return !property.IsStatic && IsAutoProperty(property) && KeepsCodeFields(property.ContainingType) ? property : null;
                case ILocalSymbol local:
                    return local;
                case IParameterSymbol parameter:
                    return parameter.ContainingSymbol is IMethodSymbol of && of.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(of) && !Entries.Any(k => Has(of, k))
                        && of.MethodKind != MethodKind.AnonymousFunction ? parameter : null;
                case IMethodSymbol method:
                    return method.MethodKind == MethodKind.Ordinary && method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method) ? method : null;
            }
            return null;
        }

        // The group a place is in, where the simulation's code keeps code there. Null for any other.
        Subscribers CodeOfPlace(ISymbol symbol) =>
            coded.Count > 0 && symbol != null && coded.TryGetValue(Definition(symbol), out var h) ? h : null;

        // The group of what an expression names: a place (`onDone`, `upgrade.apply`, `then`), or a call of a method that
        // returns code (`Pick()`). Null for any other expression, and for a method itself (`Later` in `Later(Count)`).
        Subscribers CodeOf(ExpressionSyntax e, CachedModel m)
        {
            if (coded.Count == 0 || e == null)
                return null;
            e = Strip(e);
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is IMethodSymbol && !(e is InvocationExpressionSyntax))
                return null;
            return CodeOfPlace(symbol);
        }

        void CodeGroups()
        {
            var reached = ReachedOnce();
            var parent = new Dictionary<ISymbol, ISymbol>(SymbolEqualityComparer.Default);
            var order = new List<ISymbol>();
            var made = new List<(ISymbol Place, IMethodSymbol Target, ExpressionSyntax Node, CachedModel Model)>();
            ISymbol find(ISymbol s)
            {
                var root = s;
                while (!Same(parent[root], root))
                    root = parent[root];
                while (!Same(parent[s], root))
                {
                    var next = parent[s];
                    parent[s] = root;
                    s = next;
                }
                return root;
            }
            void place(ISymbol s)
            {
                if (parent.ContainsKey(s))
                    return;
                parent[s] = s;
                order.Add(s);
            }
            void union(ISymbol a, ISymbol b)
            {
                place(a);
                place(b);
                var ra = find(a);
                var rb = find(b);
                if (!Same(ra, rb))
                    parent[rb] = ra;
            }
            void flow(ISymbol into, ExpressionSyntax value, CachedModel m)
            {
                place(into);
                value = Strip(value);
                switch (value)
                {
                    case null:
                    case LiteralExpressionSyntax _ when value.IsKind(SyntaxKind.NullLiteralExpression) || value.IsKind(SyntaxKind.DefaultLiteralExpression):
                    case DefaultExpressionSyntax _:
                        return;
                    case AnonymousFunctionExpressionSyntax lambda:
                        if (m.GetSymbolInfo(lambda).Symbol is IMethodSymbol written)
                            made.Add((into, written, lambda, m));
                        return;
                    case ConditionalExpressionSyntax either:
                        flow(into, either.WhenTrue, m);
                        flow(into, either.WhenFalse, m);
                        return;
                    case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression):
                        flow(into, b.Left, m);
                        flow(into, b.Right, m);
                        return;
                    // `(Action)Finish`: Finish
                    case CastExpressionSyntax cast when IsCodeType(m.GetTypeInfo(cast).Type):
                        flow(into, cast.Expression, m);
                        return;
                    // `new Action(Finish)`: Finish
                    case BaseObjectCreationExpressionSyntax wrapped when IsCodeType(m.GetTypeInfo(wrapped).Type) && wrapped.ArgumentList?.Arguments.Count == 1:
                        flow(into, wrapped.ArgumentList.Arguments[0].Expression, m);
                        return;
                }
                var info = m.GetSymbolInfo(value);
                var symbol = info.Symbol ?? (info.CandidateSymbols.Length == 1 ? info.CandidateSymbols[0] : null);
                if (symbol is IMethodSymbol method && !(value is InvocationExpressionSyntax))
                {
                    made.Add((into, method.OriginalDefinition, value, m));
                    return;
                }
                if (CodePlace(symbol) is ISymbol from && !(symbol is IMethodSymbol && !(value is InvocationExpressionSyntax)))
                {
                    if (heard.ContainsKey(from))
                    {
                        codeUnknown[value] = $"`{value}` holds methods added with `+=`, so it can't be passed on as one. Pass a lambda that raises it: `() => {from.Name}?.Invoke()`.";
                        return;
                    }
                    union(into, from);
                    return;
                }
                codeUnknown[value] = UnknownCode(value, symbol, m);
                codeGivenUnknown.Add(into);
            }
            // A constructor's own lines, for what it is given: `Hurt = hurt;`, `: base(hurt)`
            var constructed = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            void construct(IMethodSymbol constructor)
            {
                if (constructor.MethodKind != MethodKind.Constructor || !constructed.Add(constructor.OriginalDefinition) || !(constructor.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ConstructorDeclarationSyntax written))
                    return;
                var m = ModelOf(written.SyntaxTree);
                foreach (var node in written.DescendantNodes())
                    switch (node)
                    {
                        case AssignmentExpressionSyntax a when a.IsKind(SyntaxKind.SimpleAssignmentExpression):
                            if (CodePlace(m.GetSymbolInfo(Strip(a.Left)).Symbol) is ISymbol set && !heard.ContainsKey(set))
                                flow(set, a.Right, m);
                            break;
                        case ArgumentSyntax { Parent: { Parent: ConstructorInitializerSyntax before } } argument when m.GetSymbolInfo(before).Symbol is IMethodSymbol target:
                            if (CodePlace(ParameterOf(argument, target)) is ISymbol parameter)
                                flow(parameter, argument.Expression, m);
                            construct(target);
                            break;
                    }
            }
            foreach (var tree in GameTrees())
            {
                if (IsShownTree(tree))
                    continue;
                var m = ModelOf(tree);
                foreach (var node in tree.All<MethodDeclarationSyntax>().Where(d => MethodSubscribes(d, m, reached)).SelectMany(d => d.DescendantNodes()))
                {
                    var method = node.FirstAncestorOrSelf<MethodDeclarationSyntax>();
                    switch (node)
                    {
                        case AssignmentExpressionSyntax a when a.IsKind(SyntaxKind.SimpleAssignmentExpression):
                            if (CodePlace(m.GetSymbolInfo(Strip(a.Left)).Symbol) is ISymbol set && !heard.ContainsKey(set))
                                flow(set, a.Right, m);
                            break;
                        case BaseObjectCreationExpressionSyntax creation when m.GetSymbolInfo(creation).Symbol is IMethodSymbol constructor:
                            construct(constructor);
                            break;
                        case VariableDeclaratorSyntax v when v.Initializer != null:
                            if (CodePlace(m.GetDeclaredSymbol(v)) is ISymbol local)
                                flow(local, v.Initializer.Value, m);
                            break;
                        case ArgumentSyntax argument when argument.Parent?.Parent is ExpressionSyntax call && (call is InvocationExpressionSyntax || call is BaseObjectCreationExpressionSyntax)
                            && m.GetSymbolInfo(call).Symbol is IMethodSymbol target:
                            if (CodePlace(ParameterOf(argument, target)) is ISymbol parameter)
                                flow(parameter, argument.Expression, m);
                            break;
                        case ReturnStatementSyntax r when r.Expression != null && r.Ancestors().FirstOrDefault(x => x is AnonymousFunctionExpressionSyntax || x is LocalFunctionStatementSyntax || x is MethodDeclarationSyntax) == method:
                            if (CodePlace(m.GetDeclaredSymbol(method)) is ISymbol result)
                                flow(result, r.Expression, m);
                            break;
                        case ArrowExpressionClauseSyntax arrow when arrow.Parent == method:
                            if (CodePlace(m.GetDeclaredSymbol(method)) is ISymbol returned)
                                flow(returned, arrow.Expression, m);
                            break;
                    }
                }
            }
            if (order.Count == 0)
                return;
            // A group for each set of places a value goes between, named after its first field (else its first
            // property, parameter, local, method) in the files' order
            var groups = new Dictionary<ISymbol, Subscribers>(SymbolEqualityComparer.Default);
            var openGroups = new HashSet<Subscribers>();
            int rank(ISymbol s) => s is IFieldSymbol ? 0 : s is IPropertySymbol ? 1 : s is IParameterSymbol ? 2 : s is ILocalSymbol ? 3 : 4;
            foreach (var p in order.OrderBy(rank))
            {
                var root = find(p);
                if (!groups.TryGetValue(root, out var h))
                {
                    var owner = p is IMethodSymbol || p is IFieldSymbol || p is IPropertySymbol ? p.ContainingType : (p.ContainingSymbol as IMethodSymbol)?.ContainingType;
                    string stem = owner.Name + "_" + (p is IFieldSymbol || p is IPropertySymbol || p is IMethodSymbol ? p.Name : AroundName(p) + "_" + p.Name);
                    h = new Subscribers { Event = p, Owner = owner, Single = true, Stem = stem, Name = stem + "_call", At = p.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() };
                    groups[root] = h;
                    codeOrder.Add(h);
                }
                h.Places.Add(p);
                coded[p] = h;
                // A group's call is one function with one set of types: `Func<T, int>` of a generic method has none
                if (OpenIn(TypeHeld(p)) is ITypeParameterSymbol open && openGroups.Add(h))
                {
                    string within = open.DeclaringMethod?.Name ?? open.DeclaringType?.Name;
                    Report(p.Locations[0], "PCS0583", $"`{p.Name}` is a method that uses `{open.Name}`, the type parameter of `{within}`, which isn't supported in simulated code. Write `{within}` for the type you use it with, in place of `{open.Name}`.");
                }
            }
            foreach (var (into, target, node, m) in made)
            {
                var h = coded[into];
                if (!IsCaseMethod(target))
                {
                    string said = OneLine(node.ToString(), 48);
                    if (target.MethodKind == MethodKind.LocalFunction)
                        codeUnknown[node] = $"`{said}` is a local function, which `{into.Name}` can't hold in simulated code. Make `{target.Name}` a method of the class.";
                    else if (target.DeclaringSyntaxReferences.Length == 0)
                    {
                        string parameters = string.Join(", ", target.Parameters.Select(p => p.Name));
                        string written = target.Parameters.Length == 1 ? parameters : "(" + parameters + ")";
                        codeUnknown[node] = $"`{said}` is a {(InUnity(target.ContainingType) ? "Unity" : ".NET")} method, which `{into.Name}` can't hold in simulated code. Wrap it in a lambda: `{written} => {said}({parameters})`.";
                    }
                    else
                        codeUnknown[node] = $"`{said}` is a method of `{target.ContainingType?.Name}`, which isn't a simulated class, so `{into.Name}` can't hold it. Use a method of a simulated class, a static method or a lambda.";
                    codeGivenUnknown.Add(into);
                    continue;
                }
                if (!h.Cases.Any(c => Same(c, target)))
                    h.Cases.Add(target);
                codeMade[node] = (h, target);
                if (node is AnonymousFunctionExpressionSyntax lambda)
                {
                    lambdasApart.Add(lambda);
                    LambdaHeard(target, lambda, h, m);
                }
            }
        }

        // A type parameter a type is made with: `T` of `Func<List<T>, int>`; null where every part of it is known
        static ITypeParameterSymbol OpenIn(ITypeSymbol type)
        {
            switch (type)
            {
                case ITypeParameterSymbol parameter:
                    return parameter;
                case IArrayTypeSymbol array:
                    return OpenIn(array.ElementType);
                case INamedTypeSymbol named:
                    return named.TypeArguments.Select(OpenIn).FirstOrDefault(t => t != null);
                default:
                    return null;
            }
        }

        // The method a parameter or a local is declared in, for a group's name
        static string AroundName(ISymbol place)
        {
            ISymbol around = place.ContainingSymbol;
            while (around is IMethodSymbol inner && (inner.MethodKind == MethodKind.AnonymousFunction || inner.MethodKind == MethodKind.LocalFunction))
                around = inner.ContainingSymbol;
            return around is IMethodSymbol method ? (method.MethodKind == MethodKind.Constructor ? "new" : method.Name) : "code";
        }

        // Why the code put in a place can't be known when the simulation's code is compiled, with what to write
        static string UnknownCode(ExpressionSyntax value, ISymbol symbol, CachedModel m)
        {
            string said = OneLine(value.ToString(), 48);
            if (value is ElementAccessExpressionSyntax || symbol is IPropertySymbol { IsIndexer: true })
                return $"`{said}` is a method stored in a collection, which isn't supported in simulated code. {PickWithEnum}";
            if (symbol is IFieldSymbol || symbol is IPropertySymbol)
            {
                if (symbol.IsStatic)
                    return $"`{said}` is static, and simulated code can't keep a method in a static. Use a field of a simulated class: `public {Describe(TypeHeld(symbol))} {symbol.Name};`";
                return $"`{said}` isn't simulated, so simulated code can't know which method it holds. Set a field of a simulated class to a method or a lambda instead.";
            }
            if (m.GetTypeInfo(value).Type is INamedTypeSymbol && symbol is IMethodSymbol listed && listed.ContainingType != null && IsCollection(listed.ContainingType))
                return $"`{said}` is a method stored in a collection, which isn't supported in simulated code. {PickWithEnum}";
                return $"`{said}` comes from outside simulated code, so which method it is isn't known. Use a method or a lambda of simulated code: `= Finish;` or `= () => ...;`";
        }

        // ---- What is written ----

        // The type a place that keeps code is written as: its group's struct. Null for any other place.
        string CodeType(ISymbol symbol)
        {
            if (!(CodeOfPlace(symbol) is Subscribers h))
                return null;
            ListDeclared(h);
            return StructOf(h);
        }

        // The fields of a simulated class that keep code (Identity, `Component`)
        void CodeFields(INamedTypeSymbol type, List<string> lines)
        {
            foreach (var h in codeOrder)
                foreach (var p in h.Places.Where(p => (p is IFieldSymbol || p is IPropertySymbol) && Same(p.ContainingType, type)))
                {
                    ListDeclared(h);
                    if (StartingValue(p) is ExpressionSyntax starting && startingSaid.Add(p))
                        RefuseAt(starting, "PCS0583", StartingCode(starting, p.Name));
                    lines.Add($"// The method or the lambda the simulation's code keeps in `{p.Name}` (`which` 0 where it is null)");
                    lines.Add(StructOf(h) + " " + p.Name + ";");
                }
        }

        // A field the component keeps as the match's but Unity's object keeps as its own: Unity's side leaves plain C#'s
        // delegate alone, and the bake writes nothing for it (Identity, `Component`)
        static bool KeptAsCode(ITypeSymbol type) => type is INamedTypeSymbol named && named.TypeKind == TypeKind.Delegate && !InUnity(named);

        // An expression where it is code kept in a field: a method or a lambda made a value, `null` of a group's type,
        // `onDone != null`, a call (`onDone()`, `scale(2)`, `apply?.Invoke(p)`). Null for anything else.
        string CodeValue(ExpressionSyntax e)
        {
            if (UnsetCode(e) is string unset)
                return unset;
            if (codeMade.Count == 0 && coded.Count == 0 && codeUnknown.Count == 0)
                return null;
            if (codeUnknown.TryGetValue(e, out var why))
                return RefuseAt(e, "PCS0583", why);
            if (codeMade.TryGetValue(e, out var made))
                return MadeValue(e, made.Group, made.Target);
            // `(Action)Finish`, `new Action(Finish)`: what it wraps
            if (e is CastExpressionSyntax cast && IsCodeType(model.GetTypeInfo(cast).Type) && (codeMade.ContainsKey(Strip(cast.Expression)) || codeUnknown.ContainsKey(Strip(cast.Expression))))
                return CodeValue(Strip(cast.Expression));
            if (e is BaseObjectCreationExpressionSyntax wrapped && wrapped.ArgumentList?.Arguments.Count == 1 && IsCodeType(model.GetTypeInfo(wrapped).Type)
                && (codeMade.ContainsKey(Strip(wrapped.ArgumentList.Arguments[0].Expression)) || codeUnknown.ContainsKey(Strip(wrapped.ArgumentList.Arguments[0].Expression))))
                return CodeValue(Strip(wrapped.ArgumentList.Arguments[0].Expression));
            switch (e)
            {
                case LiteralExpressionSyntax _ when (e.IsKind(SyntaxKind.NullLiteralExpression) || e.IsKind(SyntaxKind.DefaultLiteralExpression)) && CodeExpected(e):
                    return "default";
                case DefaultExpressionSyntax _ when CodeExpected(e):
                    return "default";
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                {
                    var tested = IsNull(b.Right) ? b.Left : IsNull(b.Left) ? b.Right : null;
                    if (tested != null && CodeOf(tested, model) is Subscribers)
                        return "(" + Expression(tested) + ".which " + b.OperatorToken.Text + " 0)";
                    if (tested == null && (CodeOf(b.Left, model) != null || CodeOf(b.Right, model) != null))
                        return RefuseAt(b, "PCS0583", $"`{OneLine(b.ToString(), 48)}` compares two methods, which isn't supported in simulated code. Compare an enum kept beside them, or test each against `null`.");
                    return null;
                }
                case InvocationExpressionSyntax _:
                case ConditionalAccessExpressionSyntax _:
                {
                    var (h, arguments) = RaiseOf(e, model);
                    if (h == null || !h.Single)
                        return null;
                    return CodeCalled(e, h, arguments);
                }
            }
            // A method or a lambda made code where the simulation doesn't run the line, or put where it can't be known
            if (code != null && (e is AnonymousFunctionExpressionSyntax || e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax) && CodeExpected(e)
                && (e is AnonymousFunctionExpressionSyntax || model.GetSymbolInfo(e).Symbol is IMethodSymbol) && !(e.Parent is AssignmentExpressionSyntax given && given.Right == e
                    && (given.IsKind(SyntaxKind.AddAssignmentExpression) || given.IsKind(SyntaxKind.SubtractAssignmentExpression)))
                && !(e.Parent is ArgumentSyntax listened && listened.Parent?.Parent is InvocationExpressionSyntax add && UnityListened(add, model) != null))
            {
                if (!IsMatchCode() && !(code.Match && !code.Local))
                    return null;
                return RefuseAt(e, "PCS0583", e.Ancestors().Any(a => a is FieldDeclarationSyntax || a is PropertyDeclarationSyntax)
                    ? StartingCode(e, e.Ancestors().OfType<VariableDeclaratorSyntax>().FirstOrDefault()?.Identifier.ValueText ?? "field")
                    : PutInCollection(e) ? $"`{OneLine(e.ToString(), 48)}` can't be stored in a collection in simulated code. {PickWithEnum}"
                    : $"`{OneLine(e.ToString(), 48)}` can't be passed on here. Keep it in a field, a local or a parameter of simulated code, and call it there.");
            }
            return null;
        }

        static string StartingCode(ExpressionSyntax value, string field) =>
            $"`{OneLine(value.ToString(), 48)}` can't be a field's starting value. Set it in `[On<Events.EarlySpawned>] void OnEarlySpawned() {{ {field} = {OneLine(value.ToString(), 32)}; }}`.";

        // The value a field or an auto-property that keeps code is declared with (`Func<int> scale = Twice;`), which no
        // object of the match starts with. Null where it has none, or `null`.
        static ExpressionSyntax StartingValue(ISymbol place)
        {
            var value = place.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() switch
            {
                VariableDeclaratorSyntax v => v.Initializer?.Value,
                PropertyDeclarationSyntax p => p.Initializer?.Value,
                _ => null,
            };
            return value == null || IsNull(value) || value.IsKind(SyntaxKind.DefaultLiteralExpression) || value is DefaultExpressionSyntax ? null : value;
        }

        // Code kept in a field that no simulated code sets, called or tested in simulated code: the match's is always
        // empty, whatever plain C# or the declaration puts there. Null for any other expression.
        string UnsetCode(ExpressionSyntax e)
        {
            var on = e switch
            {
                ConditionalAccessExpressionSyntax { WhenNotNull: InvocationExpressionSyntax { Expression: MemberBindingExpressionSyntax { Name.Identifier.ValueText: "Invoke" } } } maybe => maybe.Expression,
                InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name.Identifier.ValueText: "Invoke" } access } => access.Expression,
                InvocationExpressionSyntax called => called.Expression,
                BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression) => IsNull(b.Right) ? b.Left : IsNull(b.Left) ? b.Right : null,
                _ => null,
            };
            if (on == null || code == null || localCode || !IsMatchCode() && !(code.Match && !code.Local))
                return null;
            var place = CodePlace(model.GetSymbolInfo(Strip(on)).Symbol);
            if (!(place is IFieldSymbol || place is IPropertySymbol) || heard.ContainsKey(place) || CodeOfPlace(place) is Subscribers h && (h.Cases.Count > 0 || h.Places.Any(codeGivenUnknown.Contains)))
                return null;
            if (StartingValue(place) is ExpressionSyntax starting)
            {
                if (startingSaid.Add(place))
                    RefuseAt(starting, "PCS0583", StartingCode(starting, place.Name));
                return "default";
            }
            return RefuseAt(e, "PCS1260", $"Simulated code never sets `{place.Name}`, so {(e is BinaryExpressionSyntax ? "it's always null here" : "this calls nothing")}. Set it in simulated code: `[On<Events.EarlySpawned>] void OnEarlySpawned() {{ {place.Name} = ...; }}`.");
        }

        readonly HashSet<ISymbol> startingSaid = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Whether an expression is converted to a delegate type the simulation keeps
        bool CodeExpected(ExpressionSyntax e) => IsCodeType(model.GetTypeInfo(e).ConvertedType);

        // Code handed to a collection's method (`moves.Add(Step)`, `Insert`, `Enqueue`) or set into an element of one
        // (`byKey[1] = Step;`, `slots[0] = Step;`)
        bool PutInCollection(ExpressionSyntax e) =>
            e.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol into
                && into.ContainingType != null && IsCollection(into.ContainingType)
            || e.Parent is AssignmentExpressionSyntax set && set.Right == e && Strip(set.Left) is ElementAccessExpressionSyntax;

        // A collection whose elements are code (`List<Action>`, `Action[]`, `Dictionary<int, Action>`): which method an
        // element holds can't be known when the game is compiled. (A delegate's own type arguments are no elements: a
        // `Func<Action>` returns code, which is kept.)
        static bool CodeInCollection(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => KeptAsCode(array.ElementType) || CodeInCollection(array.ElementType),
            INamedTypeSymbol named => named.TypeKind != TypeKind.Delegate && named.TypeArguments.Any(a => KeptAsCode(a) || CodeInCollection(a)),
            _ => false,
        };

        const string PickWithEnum = "Store an enum instead, and pick the method with a `switch`.";

        // `named` is what keeps it, as said: "`moves`", "What `Pick` gives"
        static string CodeCollectionSaid(string named, ITypeSymbol type, string where) =>
            $"{named} is a collection of methods (`{Describe(type)}`), which isn't supported in simulated code{where}. {PickWithEnum}";

        // A field of a simulated class that keeps code in a collection: Unity's object keeps it, plain C#'s, and the
        // simulation's code that names it is told what to write (said at the field, with the first line that names it)
        void CodeCollectionField(ISymbol member, ITypeSymbol type)
        {
            var reached = ReachedOnce();
            foreach (var r in reached.OfType<IMethodSymbol>())
                foreach (var syntax in r.DeclaringSyntaxReferences.Select(x => x.GetSyntax()).Where(x => !IsShownTree(x.SyntaxTree)))
                {
                    var m = ModelOf(syntax.SyntaxTree);
                    var named = syntax.Under<IdentifierNameSyntax>().FirstOrDefault(n => n.Identifier.ValueText == member.Name && Same(m.GetSymbolInfo(n).Symbol?.OriginalDefinition, member));
                    if (named == null)
                        continue;
                    var line = named.GetLocation().GetLineSpan();
                    Report(member.Locations[0], "PCS0583", CodeCollectionSaid($"`{member.Name}`", type, $" ({System.IO.Path.GetFileName(line.Path)} line {line.StartLinePosition.Line + 1})"));
                    return;
                }
        }

        // A method or a lambda made a value of its group's: which it is, the entity it runs for, and what a lambda takes
        // with it
        string MadeValue(ExpressionSyntax e, Subscribers h, IMethodSymbol target)
        {
            SettleRaise(h);
            if (h.Refused != null)
                return RefuseAt(e, "PCS0581", h.Refused);
            if (h.CaseRefused.TryGetValue(target, out var refused))
                return RefuseAt(e, heardLambdas.TryGetValue(target, out var lambda) && lambda.Refused != null ? "PCS0580" : CantEnd(h, target) != null ? "PCS0582" : "PCS0581", refused);
            int which = h.Cases.FindIndex(c => Same(c, target)) + 1;
            string who = SubscriberEntity(e);
            ListDeclared(h);
            if (h.Struct != null)
                return KeptSubscription(h, target, who, which);
            return HeardStruct + " { who = " + who + ", which = " + which.ToString(CultureInfo.InvariantCulture) + " }";
        }

        // A call of code kept in a field: the group's function, handed the value, what the cases need and the values
        string CodeCalled(ExpressionSyntax at, Subscribers h, ArgumentListSyntax arguments)
        {
            if (localCode) // A [View] method's, a [Local] handler's: this machine's code
                return RefuseAt(at, "PCS0581", $"A [View] method can't call `{Strip(RaisedList(at))}`, because it holds a simulated method. Call it in a [Simulate], [On<T>] or [Command] method.");
            var invoke = InvokeOf(h);
            // `scale?.Invoke(1)` of a Func is C#'s null where `scale` is, and a number of the simulation's is never null
            if (at is ConditionalAccessExpressionSyntax maybe && invoke != null && !invoke.ReturnsVoid && !(at.Parent is ExpressionStatementSyntax))
                return RefuseAt(at, "PCS0583", $"`{OneLine(at.ToString(), 48)}` may be null, which a simulated value can't be. Test it first: `{Strip(maybe.Expression)} != null ? {Strip(maybe.Expression)}({string.Join(", ", arguments.Arguments.Select(x => x.ToString()))}) : default`");
            string call = RaiseCall(at, h, arguments);
            RaiseKeeps(at, h);
            return call;
        }

        // `R Door_onDone_call(PurrHeard heard, ...)`: a call of code a group keeps, the method or the
        // lambda the value says, for the entity it was made for (as a raise calls each of its methods: WriteRaise)
        void WriteCall(Subscribers h)
        {
            var syntax = h.At ?? h.Event.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).FirstOrDefault();
            if (syntax == null)
                return;
            model = ModelOf(syntax.SyntaxTree);
            var savedCode = code;
            code = null;
            From(syntax);
            Into(SpaceOf(h.Owner), h.Owner);
            names[space + "/" + h.Name] = h.Event;
            if (output.Length > 0)
                output.Append('\n');
            var invoke = InvokeOf(h);
            var taken = new HashSet<string>(StringComparer.Ordinal) { "heard", "world", "time", "result" };
            var head = new List<string> { StructOf(h) + " heard" };
            var values = CaseHead(h, invoke, syntax, taken, head, null);
            string returns = invoke.ReturnsVoid ? "void" : TypeName(invoke.ReturnType, syntax);
            Line(0, $"// `{PlaceSaid(h)}` called: the method or the lambda it holds, for the object it was set for (nothing where it is null{(invoke.ReturnsVoid ? "" : ", which gives the result's default")})");
            WorldFunction(returns + " " + h.Name + "(" + string.Join(", ", head) + ")", () =>
            {
                if (!invoke.ReturnsVoid)
                    Line(1, "mut " + returns + " result = default;");
                var cases = h.Cases.Select((c, i) => (Case: c, Which: i + 1)).Where(x => Known(x.Case) != null && !h.CaseRefused.ContainsKey(x.Case)).ToList();
                if (cases.Count > 0)
                {
                    Line(1, "switch (heard.which)");
                    Line(1, "{");
                    foreach (var (c, which) in cases)
                    {
                        Line(2, "case " + which.ToString(CultureInfo.InvariantCulture) + ":");
                        WriteCase(h, c, which, invoke, values, null, taken, 3, invoke.ReturnsVoid ? null : "result = ");
                        Line(3, "break;");
                    }
                    Line(1, "}");
                }
                if (!invoke.ReturnsVoid)
                    Line(1, "return result;");
            });
            code = savedCode;
        }

        // What a call of code kept in a field hands a method for one of its values: the value; for a simulated object,
        // its entity where the method takes a reference, and otherwise its component, read through the World or changed
        // in an Edit of it (`handed`, WriteCase's)
        string CodeHanded(IMethodSymbol target, IParameterSymbol theirs, IParameterSymbol given, string value, Func<INamedTypeSymbol, Access, string, string> handed)
        {
            if (!IsIdentity(theirs.Type))
                return value;
            var type = (INamedTypeSymbol)theirs.Type;
            if (IsReferenceParameter(theirs))
                return Same(theirs.Type, given.Type) ? value : "Entity<" + ComponentName(type) + ">(" + value + ")";
            if (!(Known(target) is Facts callee) || !callee.Aliases.TryGetValue(theirs, out var bound) || bound.Use == Access.None)
                return "default";
            return handed(type, bound.Use, Same(theirs.Type, given.Type) ? value : "Entity<" + ComponentName(type) + ">(" + value + ")");
        }

        // A call that hands the code's own object to a method kept in the field that changes that object's fields: the
        // call would change it in an Edit beside the code's own component, whose write at the end undoes it. Why, with
        // what to write; null where it doesn't.
        string CodeHandsOwn(SyntaxNode at, Subscribers h, ArgumentListSyntax arguments)
        {
            var invoke = InvokeOf(h);
            if (invoke == null || code == null)
                return null;
            for (int i = 0; i < arguments.Arguments.Count && i < invoke.Parameters.Length; i++)
            {
                if (!IsIdentity(invoke.Parameters[i].Type))
                    continue;
                var value = Strip(arguments.Arguments[i].Expression);
                if (!(value is ThisExpressionSyntax) && !(code.Self != null && SelfEntity(value, code)))
                    continue;
                foreach (var c in h.Cases)
                    if (i < c.Parameters.Length && !IsReferenceParameter(c.Parameters[i]) && Known(c) is Facts callee && callee.Aliases.TryGetValue(c.Parameters[i], out var bound) && bound.Use == Access.Write)
                        return $"{(heardLambdas.ContainsKey(c) ? "The lambda " : "")}`{CaseName(c)}`, which `{PlaceSaid(h)}` holds, changes this object's fields, and this method would overwrite them. Have it return the value (a `Func`), and set the field here.";
            }
            return null;
        }

        // The code of a method, or of a lambda kept in a field, that may change what it is handed through a parameter.
        // Null for a method written elsewhere, and for any other lambda: a chain's is its loop, an event's a copy's.
        SyntaxNode ChangingBody(IMethodSymbol owner) => owner.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() switch
        {
            BaseMethodDeclarationSyntax method => method,
            LocalFunctionStatementSyntax local => local,
            AnonymousFunctionExpressionSyntax lambda when heardLambdas.TryGetValue(owner, out var l) && l.Subscribers.Single => lambda,
            _ => null,
        };

        // Whether a method or a lambda a group holds changes the list, or the object of the game's data, it is handed
        // at a place: C# changes the caller's, so the group's call takes it `mut` as the method does
        bool CodeParameterChanged(Subscribers h, int at) =>
            h.Cases.Any(c => at < c.Parameters.Length && (CollectionParameterChanged(c.Parameters[at]) || DataParameterChanged(c.Parameters[at])));

        // ...and an argument of a call of it (`fill(lines)`): a write of the place handed, as in a call by a name
        bool CodeArgumentChanged(ArgumentSyntax argument)
        {
            if (coded.Count == 0 || !(argument.Parent?.Parent is InvocationExpressionSyntax call))
                return false;
            var (h, arguments) = RaiseOf(call.Parent is ConditionalAccessExpressionSyntax maybe && maybe.WhenNotNull == call ? maybe : call, ModelOf(argument));
            return h != null && h.Single && CodeParameterChanged(h, arguments.Arguments.IndexOf(argument));
        }

        // A group as a message names it: its first place
        static string PlaceSaid(Subscribers h) => h.Event is IFieldSymbol || h.Event is IPropertySymbol ? h.Owner.Name + "." + h.Event.Name
            : h.Event is IMethodSymbol method ? h.Owner.Name + "." + method.Name + "()" : h.Event.Name;
    }
}
