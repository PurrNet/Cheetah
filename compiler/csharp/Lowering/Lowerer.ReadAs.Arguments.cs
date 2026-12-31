// Arguments named in a call of the library's (Unity's, Godot's, .NET's, PurrNet's own), read as the call with each in
// its parameter's place:
//
//     Mathf.Lerp(t: 0.5f, a: from, b: to)     Mathf.Lerp(from, to, 0.5f)
//     new Vector3(y: 1, x: 2, z: 3)           new Vector3(2, 1, 3)
//
// What lowers such a call takes its arguments by place, so this is the one that reads their names. C# works arguments out
// in the order they are written: where another order could give another result they are worked out in that one first
// (OrderKept). The game's own methods keep their names, which Purr has too, and works out in that order.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static SentMessages NamedAsPlaced(Reading reading)
        {
            Dictionary<SyntaxTree, List<Rewrite>> rewrites = null;
            Lowerer planner = null;
            var inOrder = new InOrderMethods();
            foreach (var tree in reading.Compilation.SyntaxTrees.Where(tree => !IsShownTree(tree)))
                foreach (var list in tree.AllOf<ArgumentListSyntax, BracketedArgumentListSyntax>().Cast<BaseArgumentListSyntax>().OrderByDescending(list => list.SpanStart)) // A call before the one it's an argument of
                {
                    if (!list.Arguments.Any(a => a.NameColon != null) || !reading.MayRun(list))
                        continue;
                    planner ??= reading.Planner();
                    planner.model = planner.ModelOf(tree);
                    var inner = rewrites != null && rewrites.TryGetValue(tree, out var done) ? done.Where(r => list.Span.Contains(r.At)).ToList() : new List<Rewrite>();
                    if (!(planner.PlacedArguments(list, inner, inOrder, r => Add(rewrites ??= new Dictionary<SyntaxTree, List<Rewrite>>(), tree, r)) is Rewrite placed))
                        continue;
                    if (inner.Count > 0)
                        rewrites[tree].RemoveAll(inner.Contains);
                    Add(rewrites ??= new Dictionary<SyntaxTree, List<Rewrite>>(), tree, placed);
                }
            return rewrites == null ? null : Rewritten(reading.Compilation, rewrites, reading.Cancel);
        }

        // The arguments in their parameters' places, with `inner` (the calls in them so written) made; null where they stay
        // as they are. `change` is given what else that takes.
        Rewrite PlacedArguments(BaseArgumentListSyntax list, List<Rewrite> inner, InOrderMethods methods, Action<Rewrite> change)
        {
            var parameters = model.GetSymbolInfo(list.Parent).Symbol switch
            {
                IMethodSymbol method when IsLibrary(method) => method.Parameters,
                IPropertySymbol { IsIndexer: true } indexer when IsLibrary(indexer) => indexer.Parameters,
                _ => default,
            };
            if (parameters.IsDefaultOrEmpty || InCallLeftOut(list))
                return null;
            var given = list.Arguments;
            var places = given.Select((a, i) => a.NameColon == null ? i : parameters.ToList().FindIndex(p => p.Name == a.NameColon.Name.Identifier.ValueText)).ToList();
            // (a `params` named is the array itself, and one not named takes what is left)
            if (places.Any(at => at < 0) || places.Distinct().Count() < places.Count || given.Count > parameters.Length)
                return null;
            bool inOrder = places.Zip(places.Skip(1), (one, next) => one < next).All(so => so);
            var ordered = inOrder ? new List<int>() : Ordered(given);
            bool asWritten = ordered.Zip(ordered.Skip(1), (one, next) => places[one] < places[next]).All(so => so);
            // PurrNet's own are Purr's functions, which have the names, but for those of what stands in for an engine's component
            if ((inOrder || !asWritten) && model.GetSymbolInfo(list.Parent).Symbol is IMethodSymbol own && IsPurrApi(own) && !(own.ContainingType is { TypeKind: TypeKind.Class, IsStatic: false, IsAbstract: false }))
                return null;
            var others = new Dictionary<int, Action<Rewrite>>();
            if (!asWritten && !OrderKept(list, parameters, places, ordered, inner, methods, others, change))
                return null;
            var placed = new Rewrite(list.Arguments.Span);
            for (int at = 0; at <= places.Max(); at++)
            {
                if (at > 0)
                    placed.Write(", ");
                int from = places.IndexOf(at);
                if (from >= 0)
                {
                    var argument = given[from];
                    if (others.TryGetValue(from, out var other))
                        other(placed);
                    else CopyWith(placed, TextSpan.FromBounds(argument.NameColon == null ? argument.SpanStart : argument.NameColon.Span.End, argument.Span.End), inner);
                    continue;
                }
                if (!(Omitted(parameters[at]) is string left))
                    return null;
                placed.Write(left);
            }
            return placed;
        }

        // What a parameter that is left out is given, as C#; null for one that can't be written.
        static string Omitted(IParameterSymbol parameter)
        {
            if (!parameter.HasExplicitDefaultValue)
                return null;
            string type = parameter.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
            if (!(parameter.ExplicitDefaultValue is object value))
                return parameter.Type.IsReferenceType || parameter.Type.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T ? "null" : "default(" + type + ")";
            if (value is float endless && float.IsInfinity(endless))
                return endless > 0 ? "float.PositiveInfinity" : "float.NegativeInfinity";
            return parameter.Type.TypeKind == TypeKind.Enum ? "(" + type + ")(" + value + ")" : SymbolDisplay.FormatPrimitive(value, quoteStrings: true, useHexadecimalNumbers: false) + (value is float ? "f" : "");
        }

        // A library's, whose calls are lowered by what they are. (A game's own in another assembly keeps its names.)
        static bool IsLibrary(ISymbol symbol)
        {
            var space = symbol?.ContainingNamespace;
            while (space?.ContainingNamespace is { IsGlobalNamespace: false } outer)
                space = outer;
            return symbol != null && symbol.DeclaringSyntaxReferences.Length == 0 && !IsGenerated(symbol) && (space?.Name is "System" or "UnityEngine" or "Unity" or "Godot" || IsPurrApi(symbol));
        }

        // Of a call's arguments, in the order written, those whose order can be told: they do something, or read what one
        // that does may change.
        List<int> Ordered(SeparatedSyntaxList<ArgumentSyntax> given)
        {
            // (A lambda and a place by `ref` or `out` are the same whenever they're named: what they do, the call does)
            bool works(ArgumentSyntax a) => !(Strip(a.Expression) is AnonymousFunctionExpressionSyntax || (a.RefKindKeyword.IsKind(SyntaxKind.OutKeyword) || a.RefKindKeyword.IsKind(SyntaxKind.RefKeyword))
                && Strip(a.Expression) is IdentifierNameSyntax or DeclarationExpressionSyntax or MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax });
            var written = WrittenIn(given.Where(works));
            bool runs = given.Any(a => works(a) && !Calm(a.Expression));
            return Enumerable.Range(0, given.Count).Where(i => works(given[i]) && !(Calm(given[i].Expression) && (!runs || given[i].Expression.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().All(name => SteadyName(name, written))))).ToList();
        }

        HashSet<ISymbol> WrittenIn(IEnumerable<ArgumentSyntax> given) =>
            new HashSet<ISymbol>(given.SelectMany(a => Writes(a)).Select(target => model.GetSymbolInfo(Root(target)).Symbol).Where(s => s != null), SymbolEqualityComparer.Default);

        // Whether a name reads the same whatever runs before it, where that writes no more than `written` of the code's own.
        bool SteadyName(SimpleNameSyntax name, HashSet<ISymbol> written) =>
            model.GetSymbolInfo(name).Symbol is ISymbol read && !written.Contains(read)
            && (read is ILocalSymbol || read is IParameterSymbol || read is ITypeSymbol || read is INamespaceSymbol || read is IFieldSymbol { IsConst: true } || read is IFieldSymbol { IsStatic: true, IsReadOnly: true }
                || read is IPropertySymbol { IsStatic: true, SetMethod: null, ContainingType: { TypeKind: TypeKind.Struct } } named && Same(named.Type, named.ContainingType) && IsLibrary(named) // (`Vector3.zero`)
                || read is IFieldSymbol { ContainingType: { TypeKind: TypeKind.Struct } } && name.Parent is MemberAccessExpressionSyntax of && of.Name == name);

        // ---- An order that shows ----

        // The methods that work arguments out in an order, each at the end of the class whose code calls it.
        sealed class InOrderMethods
        {
            public readonly Dictionary<TypeDeclarationSyntax, (Rewrite End, Dictionary<string, string> Named)> Of = new Dictionary<TypeDeclarationSyntax, (Rewrite, Dictionary<string, string>)>();
            public readonly HashSet<string> Taken = new HashSet<string>();
        }

        // Arguments (`ordered`, in the order written) worked out in that order before the call takes them by place. In
        // locals, where the statement's first to do anything is the call:
        //
        //     at = Mathf.Lerp(t: Next(), a: from, b: 5);          var t = Next(); var a = from; at = Mathf.Lerp(a, 5, t);
        //
        // and by a method anywhere else, as in a condition, which may come to the call at times or each time round:
        //
        //     while (Mathf.Lerp(t: Next(), a: from, b: 5) < 3)    while (Mathf.Lerp(InOrder(Next(), from, out var t), 5, t) < 3)
        //                                                         static float InOrder(float t, float a, out float tOut) { tOut = t; return a; }
        //
        // `others`: what stands in each one's place. False for a call that has neither.
        bool OrderKept(BaseArgumentListSyntax list, IReadOnlyList<IParameterSymbol> parameters, List<int> places, List<int> ordered, List<Rewrite> inner, InOrderMethods methods, Dictionary<int, Action<Rewrite>> others, Action<Rewrite> change)
        {
            var given = list.Arguments;
            var type = list.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault();
            var body = list.Ancestors().FirstOrDefault(a => a is BlockSyntax || a is ArrowExpressionClauseSyntax);
            if (!(type is ClassDeclarationSyntax || type is StructDeclarationSyntax) || body == null || body.Ancestors().OfType<TypeDeclarationSyntax>().First() != type)
                return false;
            ITypeSymbol natural(int i) => model.GetTypeInfo(given[i].Expression).Type;
            ITypeSymbol typeOf(int i) => natural(i) ?? parameters[places[i]].Type;
            if (ordered.Any(i => !given[i].RefKindKeyword.IsKind(SyntaxKind.None) || !CanBeHanded(typeOf(i)) || parameters[places[i]].IsParams && !(typeOf(i) is IArrayTypeSymbol)))
                return false;
            string wanted(int i) => SyntaxFacts.GetKeywordKind(parameters[places[i]].Name) == SyntaxKind.None ? parameters[places[i]].Name : parameters[places[i]].Name + "Given";
            string typeText(int i, SyntaxNode at) => typeOf(i).ToMinimalDisplayString(model, at.SpanStart);

            if (list.FirstAncestorOrSelf<StatementSyntax>() is StatementSyntax s && FirstToRun(list, s, WrittenIn(ordered.Select(i => given[i]))))
            {
                bool line = s.Parent is BlockSyntax || s.Parent is SwitchSectionSyntax;
                var ahead = new Rewrite(new TextSpan(s.SpanStart, 0), line ? null : "{ ");
                foreach (int i in ordered)
                {
                    string name = FoundName(s, wanted(i));
                    var span = given[i].Expression.Span;
                    ahead.Write((natural(i) == null || Strip(given[i].Expression) is ImplicitObjectCreationExpressionSyntax ? typeText(i, s) : "var") + " " + name + " = ", span);
                    CopyWith(ahead, span, inner);
                    ahead.Write("; ");
                    others[i] = to => to.Write(name, span);
                }
                change(ahead);
                if (!line)
                    change(new Rewrite(new TextSpan(s.Span.End, 0), " }"));
                return true;
            }

            if (list.Ancestors().TakeWhile(a => a != type).Any(a => a is QueryExpressionSyntax) || ordered.Any(i => given[i].Expression.DescendantNodesAndSelf().Any(n => n is AwaitExpressionSyntax)))
                return false;
            var end = type.CloseBraceToken;
            string at(int i) => typeOf(i).ToMinimalDisplayString(model, end.SpanStart);
            var outs = ordered.OrderBy(i => places[i]).ToList();
            int first = outs[0];
            outs.RemoveAt(0);
            string does = "(" + string.Join(", ", ordered.Select(i => at(i) + " " + wanted(i)).Concat(outs.Select(i => "out " + at(i) + " " + wanted(i) + "Out"))) + ") { "
                + string.Concat(outs.Select(i => wanted(i) + "Out = " + wanted(i) + "; ")) + "return " + wanted(first) + "; }\n";
            if (!methods.Of.TryGetValue(type, out var own))
            {
                methods.Of[type] = own = (new Rewrite(new TextSpan(end.SpanStart, 0)), new Dictionary<string, string>());
                change(own.End);
            }
            string key = at(first) + does;
            if (!own.Named.TryGetValue(key, out string method))
            {
                method = "InOrder";
                for (int n = 2; methods.Taken.Contains(method) || compilation.GetSymbolsWithName(method, SymbolFilter.TypeAndMember).Any(); n++)
                    method = "InOrder" + n;
                methods.Taken.Add(method);
                own.Named[key] = method;
                own.End.Write("static " + at(first) + " " + method + does);
            }
            var names = outs.ToDictionary(i => i, i => FoundName(list, wanted(i)));
            others[first] = to =>
            {
                to.Write(method + "(");
                foreach (int i in ordered)
                {
                    if (i != ordered[0])
                        to.Write(", ");
                    CopyWith(to, given[i].Expression.Span, inner);
                }
                to.Write(string.Concat(outs.Select(i => ", out var " + names[i])) + ")");
            };
            foreach (int i in outs)
                others[i] = to => to.Write(names[i], given[i].Expression.Span);
            return true;
        }

        // A value of a type a method can be handed, and hand back.
        static bool CanBeHanded(ITypeSymbol type) =>
            type != null && type.TypeKind != TypeKind.Error && type.TypeKind != TypeKind.Pointer && type.TypeKind != TypeKind.Delegate && type.TypeKind != TypeKind.TypeParameter && type.TypeKind != TypeKind.Dynamic
            && !type.IsRefLikeType && !type.IsAnonymousType && type.SpecialType != SpecialType.System_Void
            && (type as INamedTypeSymbol)?.TypeArguments.All(CanBeHanded) != false && (!(type is IArrayTypeSymbol array) || CanBeHanded(array.ElementType));

        // Whether a statement always comes to a call, once, and what it works out before the call's arguments is the same
        // after them: they can be worked out in lines before it. `written`: what of the code's own they write.
        bool FirstToRun(BaseArgumentListSyntax list, StatementSyntax s, HashSet<ISymbol> written)
        {
            if (!(s is ExpressionStatementSyntax || s is LocalDeclarationStatementSyntax { Declaration: { Variables: { Count: 1 } } } || s is ReturnStatementSyntax || s is IfStatementSyntax || s is SwitchStatementSyntax || s is YieldStatementSyntax || s is ForEachStatementSyntax)
                || s.Parent is LabeledStatementSyntax || s is LocalDeclarationStatementSyntax && !(s.Parent is BlockSyntax || s.Parent is SwitchSectionSyntax)
                || !Always(list, s) || list.Ancestors().TakeWhile(a => a != s).Any(a => a is AnonymousFunctionExpressionSyntax || a is QueryExpressionSyntax || a is InitializerExpressionSyntax))
                return false;
            foreach (var node in s.DescendantNodes(n => !(n is StatementSyntax) || n == s).Where(n => n.Span.End <= list.SpanStart))
            {
                if (node is AssignmentExpressionSyntax || node is InvocationExpressionSyntax || node is BaseObjectCreationExpressionSyntax || node is AwaitExpressionSyntax || node is ElementAccessExpressionSyntax || node is DeclarationExpressionSyntax || node is AnonymousFunctionExpressionSyntax
                    || node is PostfixUnaryExpressionSyntax || node is PrefixUnaryExpressionSyntax u && (u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression)))
                    return false;
                // (a place that is only given what the line comes to, the name of a method that is called with it, and the object's own transform)
                if (!(node is SimpleNameSyntax name) || name.Parent is NameColonSyntax || SteadyName(name, written)
                    || WithReceiver(name) is var whole && whole.Parent is AssignmentExpressionSyntax set && set.Left == whole && set.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    || model.GetSymbolInfo(name).Symbol is IMethodSymbol && whole.Parent is InvocationExpressionSyntax called && called.Span.Contains(list.Span)
                    || model.GetSymbolInfo(name).Symbol is IPropertySymbol { Name: "transform" or "gameObject" } own && IsUnity(own.ContainingType) && (whole == name || whole is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax }))
                    continue;
                return false;
            }
            return true;
        }

        // Whether a statement comes to an expression in it whatever the rest comes to.
        static bool Always(SyntaxNode whole, StatementSyntax s) =>
            !whole.Ancestors().TakeWhile(a => a != s).Any(a => a is ConditionalExpressionSyntax c && !c.Condition.Span.Contains(whole.Span) || a is ConditionalAccessExpressionSyntax o && !o.Expression.Span.Contains(whole.Span) || a is SwitchExpressionSyntax w && !w.GoverningExpression.Span.Contains(whole.Span)
                || a is AssignmentExpressionSyntax { RawKind: (int)SyntaxKind.CoalesceAssignmentExpression }
                || a is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.LogicalAndExpression) || b.IsKind(SyntaxKind.LogicalOrExpression) || b.IsKind(SyntaxKind.CoalesceExpression)) && b.Right.Span.Contains(whole.Span));

        // The calls of the library's in a body whose arguments still have their names: they can't be put in order.
        void NamedRefused(SyntaxNode body)
        {
            foreach (var list in body.Under<ArgumentListSyntax>())
                if (list.Arguments.FirstOrDefault(a => a.NameColon != null) is ArgumentSyntax named && model.GetSymbolInfo(list.Parent).Symbol is IMethodSymbol method
                    && IsLibrary(method) && !IsPurrApi(method) && !InCallLeftOut(list))
                    NamedRefused(named, list, method);
        }

        void NamedRefused(ArgumentSyntax named, BaseArgumentListSyntax arguments, IMethodSymbol method)
        {
            string name = method.MethodKind == MethodKind.Constructor ? "new " + method.ContainingType.Name : method.ContainingType.Name + "." + method.Name;
            string order = string.Join(", ", method.Parameters.Take(Math.Max(arguments.Arguments.Count, 1)).Select(p => p.Name));
            var works = arguments.Arguments.FirstOrDefault(a => !Calm(a.Expression)) ?? named;
            RefuseAt(named, "PCS0200", $"`{name}`'s named arguments are out of order, and `{works.Expression}` must run in the order written. Store it in a local on the line before, then call `{name}({order})`.");
        }
    }
}
