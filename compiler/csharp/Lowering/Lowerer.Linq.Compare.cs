// A sort in an order of the game's own.
// `list.Sort((a, b) => ...)` was the one form: Purr's `list.Sort(a, b) { return ...; }`, whose block
// says whether `a` goes first (Lowerer.Statements.cs, BlockCall). The same order is now taken as C# hands it too:
// `Array.Sort(array)` and `Array.Sort(array, ...)` (an array is a list: Lowerer.Arrays.cs); a comparison written as
// `delegate (a, b) { ... }`, as a static method of the game's by its name, or as `Comparer<T>.Create(...)`;
// `Comparer<T>.Default` and the `StringComparer`s, the orders there are; and an object of a comparer class of the
// game's that keeps nothing, whose `Compare` is written in the block. Purr's sort is stable, a merge sort: of two that
// compare equal the first stays first. .NET's `List.Sort` and `Array.Sort` promise no order of those (an introsort:
// unity/dev.purrnet.cheetah/Documentation~/linq.md says it). The rest is refused with what to write.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // `list.Sort(...)` with an order that is no lambda, and `Array.Sort(...)`: written, or refused with what to write.
        // False for any other statement, and for `list.Sort()` and `list.Sort((a, b) => ...)`, written as before.
        bool SortStatement(ExpressionSyntax e, int depth)
        {
            if (!(Strip(e) is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.Name != "Sort")
                return false;
            var args = call.ArgumentList.Arguments;
            bool array = method.IsStatic && method.ContainingType?.SpecialType == SpecialType.System_Array;
            ExpressionSyntax list;
            List<ArgumentSyntax> rest;
            if (array && args.Count > 0)
            {
                list = args[0].Expression;
                rest = args.Skip(1).ToList();
            }
            else if (!array && IsCollection(method.ContainingType, "List") && call.Expression is MemberAccessExpressionSyntax on)
            {
                if (args.Count == 0 || args.Count == 1 && Strip(args[0].Expression) is ParenthesizedLambdaExpressionSyntax)
                    return false;
                list = on.Expression;
                rest = args.ToList();
            }
            else
                return false;
            string sort = array ? "Array.Sort" : "Sort";
            // Two arrays sorted by the first's elements, and a part of one
            if (rest.Count > 0 && model.GetTypeInfo(rest[0].Expression).Type is IArrayTypeSymbol)
            {
                RefuseAt(call, "PCS0551", "`Array.Sort(keys, items)` isn't supported in simulated code. Put each pair in a struct and sort one list: `pairs.Sort((a, b) => a.key.CompareTo(b.key));`");
                return true;
            }
            if (rest.Any(a => model.GetTypeInfo(a.Expression).Type?.SpecialType == SpecialType.System_Int32))
            {
                RefuseAt(call, "PCS0551", $"`{sort}` can't sort part of a list in simulated code. Copy that part to its own list, sort it, and copy it back.");
                return true;
            }
            // (An array made on the line, or one in an element of a list, is said by PCS0015: Collections.Methods,
            // CollectionArguments, which Code's Analyze runs on every body)
            if (array && (!IsPlace(list) || Strip(list) is ElementAccessExpressionSyntax))
                return true;
            if (!IsPlace(list) || !Calm(list))
            {
                RefuseAt(list, "PCS0551", $"Store `{Short(list)}` in a local before sorting it.");
                return true;
            }
            if (array && IsFixedArray(list))
            {
                RefuseAt(list, "PCS0551", $"`{Short(list)}` has a fixed length, so it can't be sorted. Remove `[Length]` from the field.");
                return true;
            }
            var element = ElementOf(model.GetTypeInfo(list).Type);
            string target = Expression(list);
            string sorting = array ? "Array.Sort(" + Short(list) + ", " : Short(list) + ".Sort(";
            if (rest.Count == 0)
                return PlainSort(call, target, element, depth, sort, sorting);
            var order = Strip(rest[0].Expression);
            switch (order)
            {
                // `(a, b) => ...`, `delegate (Item a, Item b) { ... }`
                case AnonymousFunctionExpressionSyntax given when SortParameters(given) is IReadOnlyList<ParameterSyntax> two:
                    SortBlock(target, SortName(two[0]), SortName(two[1]), given.Body, depth);
                    return true;
                // `Comparer<T>.Create((a, b) => ...)`: the comparison it is made of
                case InvocationExpressionSyntax create when model.GetSymbolInfo(create).Symbol is IMethodSymbol made && made.Name == "Create" && IsDotNetComparer(made.ContainingType)
                        && create.ArgumentList.Arguments.Count == 1 && Strip(create.ArgumentList.Arguments[0].Expression) is AnonymousFunctionExpressionSyntax inner
                        && SortParameters(inner) is IReadOnlyList<ParameterSyntax> pair:
                    SortBlock(target, SortName(pair[0]), SortName(pair[1]), inner.Body, depth);
                    return true;
            }
            var symbol = model.GetSymbolInfo(order).Symbol ?? model.GetSymbolInfo(order).CandidateSymbols.FirstOrDefault();
            // `Comparer<T>.Default`: the order the element has
            if (DefaultComparer(order, model))
                return PlainSort(call, target, element, depth, sort, sorting);
            // `StringComparer.Ordinal`, `OrdinalIgnoreCase` and the cultures': text in its ordinal order (Linq.Order)
            if (TextComparer(order, model) is string text && IsText(element))
            {
                CultureNamed(rest[0], "StringComparer." + text);
                string a = ChainName("a", call), b = ChainName("b", call);
                Line(depth, target + ".Sort(" + a + ", " + b + ")");
                Line(depth, "{");
                Line(depth + 1, "return " + (text.EndsWith("IgnoreCase", System.StringComparison.Ordinal) ? a + ".ToUpper().CompareTo(" + b + ".ToUpper()) < 0" : a + ".CompareTo(" + b + ") < 0") + ";");
                Line(depth, "}");
                return true;
            }
            // A method of the game's by its name: called in the block
            if (symbol is IMethodSymbol named && !(order is AnonymousFunctionExpressionSyntax) && named.Parameters.Length == 2 && named.ReturnType.SpecialType == SpecialType.System_Int32
                && named.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(named))
            {
                if (!named.IsStatic)
                {
                    RefuseAt(order, "PCS0551", $"`{named.Name}` must be `static` to be used as a comparison. Or use a lambda: `{sorting}(a, b) => {named.Name}(a, b));`");
                    return true;
                }
                Reach(named);
                string a = ChainName("a", call), b = ChainName("b", call);
                Line(depth, target + ".Sort(" + a + ", " + b + ")");
                Line(depth, "{");
                Line(depth + 1, "return " + Reference(named) + "(" + a + ", " + b + ") < 0;");
                Line(depth, "}");
                return true;
            }
            // An object of a comparer class of the game's, made in the call: its `Compare` in the block
            var type = model.GetTypeInfo(order).Type;
            if (order is BaseObjectCreationExpressionSyntax making && GameComparer(type, element) is MethodDeclarationSyntax compare)
            {
                if ((ComparerRefused(making, (INamedTypeSymbol)type, compare) ?? NamesClash(call, (INamedTypeSymbol)type, compare)) is string why)
                {
                    RefuseAt(order, "PCS0551", why);
                    return true;
                }
                InlineCompare(call, target, compare, depth);
                return true;
            }
            RefuseAt(order, "PCS0551", OrderRefused(order, symbol, type, element, sorting));
            return true;
        }

        // A sort by the element's own order: numbers, enums and text (ordinal), as `list.Sort()` is.
        bool PlainSort(InvocationExpressionSyntax call, string target, ITypeSymbol element, int depth, string sort, string sorting)
        {
            if (!Ordered(element) && !IsText(element))
            {
                RefuseAt(call, "PCS0551", $"`{sort}` needs a comparison to sort `{element?.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}`: `{sorting}(a, b) => a.{OrderedField(element)}.CompareTo(b.{OrderedField(element)}));`");
                return true;
            }
            string a = ChainName("a", call), b = ChainName("b", call);
            Line(depth, target + ".Sort(" + a + ", " + b + ")");
            Line(depth, "{");
            Line(depth + 1, "return " + Precedes(a, b, element) + ";");
            Line(depth, "}");
            return true;
        }

        // A field of the element a refusal can name as what to sort by: its first number, enum or text, else `x`.
        static string OrderedField(ITypeSymbol element) =>
            element?.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => !f.IsStatic && !f.IsImplicitlyDeclared && f.DeclaredAccessibility == Accessibility.Public && (Ordered(f.Type) || IsText(f.Type)))?.Name ?? "x";

        // The two parameters of a comparison written in the call: a lambda's, an anonymous method's (null for one with
        // none, `delegate { ... }`).
        static IReadOnlyList<ParameterSyntax> SortParameters(AnonymousFunctionExpressionSyntax f) => f switch
        {
            ParenthesizedLambdaExpressionSyntax l when l.ParameterList.Parameters.Count == 2 => l.ParameterList.Parameters,
            AnonymousMethodExpressionSyntax d when d.ParameterList?.Parameters.Count == 2 => d.ParameterList.Parameters,
            _ => null,
        };

        // Purr's sort with the comparison's body as its block: an expression is whether `a` goes first, a block's
        // `return`s are (Statements, Return).
        // A comparison's parameter: by another name where a local outside has its own, which Purr can't hide
        string SortName(ParameterSyntax parameter)
        {
            string name = parameter.Identifier.ValueText;
            var outside = parameter.Ancestors().OfType<AnonymousFunctionExpressionSyntax>().First();
            return model.LookupSymbols(outside.SpanStart, name: name).Any(s => s is ILocalSymbol || s is IParameterSymbol) ? renamed[model.GetDeclaredSymbol(parameter)] = ChainName(name, outside) : name;
        }

        void SortBlock(string target, string a, string b, SyntaxNode body, int depth)
        {
            if (!ComparisonAllowed(body, "Sort")) // (Lowerer.Linq.Changing.cs)
                return;
            Line(depth, target + ".Sort(" + a + ", " + b + ")");
            Line(depth, "{");
            bool saved = sortComparison;
            sortComparison = true;
            try
            {
                if (body is ExpressionSyntax value)
                    Line(depth + 1, "return " + Comparison(value) + ";");
                else
                    foreach (var statement in ((BlockSyntax)body).Statements)
                        Statement(statement, depth + 1);
            }
            finally
            {
                sortComparison = saved;
            }
            Line(depth, "}");
        }

        // `Comparer<int>.Default`, of a number, an enum or text: the order the simulation gives them with no comparer
        // (a sort step's too: `OrderBy(x => x.hp, Comparer<int>.Default)`, Linq.Order's SortLambda).
        static bool DefaultComparer(ExpressionSyntax e, CachedModel m) =>
            m.GetSymbolInfo(Strip(e)).Symbol is IPropertySymbol p && p.IsStatic && p.Name == "Default" && IsDotNetComparer(p.ContainingType)
            && p.ContainingType.TypeArguments.Length == 1 && (Ordered(p.ContainingType.TypeArguments[0]) || IsText(p.ContainingType.TypeArguments[0]));

        // `Comparer<T>`, .NET's.
        static bool IsDotNetComparer(INamedTypeSymbol type) =>
            type != null && type.Name == "Comparer" && type.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic";

        // A comparer class of the game's for the element: its `Compare(T, T)`, where it has a body. Null for any other type.
        MethodDeclarationSyntax GameComparer(ITypeSymbol type, ITypeSymbol element)
        {
            if (!(type is INamedTypeSymbol named) || named.TypeKind != TypeKind.Class || named.DeclaringSyntaxReferences.Length == 0 || IsGenerated(named) || element == null)
                return null;
            if (!named.AllInterfaces.Any(i => i.Name == "IComparer" && i.TypeArguments.Length == 1 && Same(i.TypeArguments[0], element)
                    && i.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic"))
                return null;
            var compare = named.GetMembers("Compare").OfType<IMethodSymbol>().FirstOrDefault(m => !m.IsStatic && m.Parameters.Length == 2 && Same(m.Parameters[0].Type, element) && Same(m.Parameters[1].Type, element));
            return compare?.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax syntax && (syntax.Body != null || syntax.ExpressionBody != null) ? syntax : null;
        }

        // Why an object of a comparer class of the game's can't be written as its `Compare`: it keeps something, is
        // made from something, comes from another class, or its `Compare` reaches more of it. Null where it can.
        string ComparerRefused(BaseObjectCreationExpressionSyntax making, INamedTypeSymbol type, MethodDeclarationSyntax compare)
        {
            string instead = "Use a lambda in the call instead: `(a, b) => ...`.";
            if (type.BaseType != null && type.BaseType.SpecialType != SpecialType.System_Object)
                return $"`{type.Name}` can't be used to sort here, because it inherits from `{type.BaseType.Name}`. {instead}";
            var kept = type.GetMembers().FirstOrDefault(m => !m.IsStatic && !m.IsImplicitlyDeclared && (m is IFieldSymbol || m is IPropertySymbol));
            if (kept != null)
                return $"`{type.Name}` can't be used to sort here, because it stores `{kept.Name}`. {instead}";
            if ((making.ArgumentList?.Arguments.Count ?? 0) > 0 || making.Initializer != null)
                return $"`{type.Name}` can't be used to sort here, because it's created with values. {instead}";
            var m = ModelOf(compare);
            var reached = compare.DescendantNodes().FirstOrDefault(n => n is ThisExpressionSyntax || n is BaseExpressionSyntax
                || n is SimpleNameSyntax name && m.GetSymbolInfo(name).Symbol is ISymbol s && !s.IsStatic && Same(s.ContainingType, type) && !(s is IParameterSymbol || s is ILocalSymbol));
            if (reached != null)
                return $"`{type.Name}` can't be used to sort here, because its `Compare` uses `{reached}`. {instead}";
            return null;
        }

        // Why a comparer's `Compare` can't be written into the sort where it stands: a local it declares has a name the
        // calling method names too (its own local or parameter, or one the lowering wrote), which Purr's block can't
        // declare again. Null where none has. (Its locals keep their names: the lowering's declarations write a
        // local's own name.)
        string NamesClash(InvocationExpressionSyntax call, INamedTypeSymbol type, MethodDeclarationSyntax compare)
        {
            var member = (SyntaxNode)call.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().FirstOrDefault() ?? call.SyntaxTree.GetRoot();
            var declared = compare.Body?.DescendantNodes().Select(n => n switch
            {
                VariableDeclaratorSyntax v => v.Identifier.ValueText,
                SingleVariableDesignationSyntax d => d.Identifier.ValueText,
                ForEachStatementSyntax f => f.Identifier.ValueText,
                _ => null,
            }).Where(n => n != null) ?? Enumerable.Empty<string>();
            declared = declared.Concat(compare.ExpressionBody?.Under<SingleVariableDesignationSyntax>().Select(d => d.Identifier.ValueText) ?? Enumerable.Empty<string>());
            string clash = declared.FirstOrDefault(name => Declares(member, name) || code != null && code.Taken.Contains(name)
                || chainTaken.TryGetValue(member, out var taken) && taken.Contains(name)
                || model.LookupSymbols(call.SpanStart, name: name).Any(NamedBare)
                || compare.ParameterList.Parameters.Any(p => ChainName(p.Identifier.ValueText, call) == name));
            return clash == null ? null
                : $"`{type.Name}.Compare` and this method both declare `{clash}`. Rename it in `{type.Name}.Compare`, or use a lambda in the call: `(a, b) => ...`.";
        }

        // The comparer's `Compare` as the sort's block, its two parameters named as the block's.
        void InlineCompare(InvocationExpressionSyntax call, string target, MethodDeclarationSyntax compare, int depth)
        {
            // (named where the sort is, and read where the comparison is, which can be another file)
            var saved = model;
            var its = ModelOf(compare);
            var first = its.GetDeclaredSymbol(compare.ParameterList.Parameters[0]);
            var second = its.GetDeclaredSymbol(compare.ParameterList.Parameters[1]);
            string a = ChainName(first.Name, call), b = ChainName(second.Name, call);
            model = its;
            renamed[first] = a;
            renamed[second] = b;
            try
            {
                ReachParts(compare);
                SortBlock(target, a, b, (SyntaxNode)compare.ExpressionBody?.Expression ?? compare.Body, depth);
            }
            finally
            {
                renamed.Remove(first);
                renamed.Remove(second);
                model = saved;
            }
        }

        // What an order handed some other way is refused with: what to write in the call (`sorting` is the call up to
        // its order, `pieces.Sort(`, `Array.Sort(row, `).
        string OrderRefused(ExpressionSyntax order, ISymbol symbol, ITypeSymbol type, ITypeSymbol element, string sorting)
        {
            // A comparison kept in a local or a field, made of a lambda: that lambda, in the call
            var made = (symbol is ILocalSymbol || symbol is IFieldSymbol) && symbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared
                && declared.Initializer != null && Strip(declared.Initializer.Value) is AnonymousFunctionExpressionSyntax lambda ? lambda : null;
            string by = Ordered(element) || IsText(element) ? "" : "." + OrderedField(element);
            string written = made != null ? sorting + made + ")" : sorting + $"(a, b) => a{by}.CompareTo(b{by}))";
            if (type is INamedTypeSymbol delegated && delegated.TypeKind == TypeKind.Delegate)
                return $"A stored comparison like `{Short(order)}` can't be used here. Write it in the call: `{written};`";
            if (type is INamedTypeSymbol comparer && comparer.DeclaringSyntaxReferences.Length > 0 && comparer.TypeKind == TypeKind.Class)
                return $"Create the comparer in the call: `{sorting}new {comparer.Name}());`";
            return $"`{Short(order)}` can't be used as a sort order in simulated code. Write a comparison in the call: `{written};`";
        }

        // A comparer of the game's made where a sort is handed it (`list.Sort(new ByHealth())`, `OrderBy(x => x, new
        // ByHealth())`): the lowering's to write or refuse, no ask of plain C#'s (Identity.Shown, AsksUnity's hook).
        bool ComparerHanded(ExpressionSyntax e, CachedModel m) =>
            e is BaseObjectCreationExpressionSyntax && m.GetTypeInfo(e).Type is INamedTypeSymbol type && type.DeclaringSyntaxReferences.Length > 0
            && type.AllInterfaces.Any(i => i.Name == "IComparer" && i.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic")
            && e.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol sorting
            && (sorting.Name == "Sort" && (IsCollection(sorting.ContainingType, "List") || sorting.ContainingType?.SpecialType == SpecialType.System_Array)
                || IsLinq(sorting) && sorting.Name is "OrderBy" or "OrderByDescending" or "ThenBy" or "ThenByDescending" or "MinBy" or "MaxBy");

        // `OrderBy(x => Random.value).First()`: a shuffle with something after its sort, where .NET rolls the keys in another way
        // in one version and another. The shuffle written as a loop is said, a roll for each place from the last (Fisher and
        // Yates), which lowers as it reads. Null where the key rolls nothing, or the step is no sort.
        string ShuffleRefused(InvocationExpressionSyntax step, string name, LambdaExpressionSyntax key)
        {
            if (!(name is "OrderBy" or "OrderByDescending" or "ThenBy" or "ThenByDescending") || !key.Body.DescendantNodesAndSelf().Any(n =>
                    (n is MemberAccessExpressionSyntax || n is InvocationExpressionSyntax) && model.GetSymbolInfo(n).Symbol is ISymbol rolled
                    && (rolled is IPropertySymbol || rolled is IMethodSymbol) && rolled.ContainingType?.Name == "Random"))
                return null;
            string rows = name.StartsWith("OrderBy", System.StringComparison.Ordinal) && step.Expression is MemberAccessExpressionSyntax on ? Short(on.Expression) : "items";
            return $"`{name}` with a random key doesn't work in simulated code. Shuffle in a loop: "
                + $"`var shuffled = {rows}.ToList(); for (int i = shuffled.Count - 1; i > 0; i--) {{ int j = Random.Range(0, i + 1); (shuffled[i], shuffled[j]) = (shuffled[j], shuffled[i]); }}`";
        }

        // A sort step's comparer (`OrderBy(x => x.hp, comparer)`, `MaxBy(x => x.hp, comparer)`): read by no loop, the
        // step's to write or refuse (ChainLambda), and no part of what a chain reads before its line.
        bool SortComparer(ExpressionSyntax a) =>
            a.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax step
            && StepName(step, model) is "OrderBy" or "OrderByDescending" or "ThenBy" or "ThenByDescending" or "MinBy" or "MaxBy" && IsComparer(model.GetTypeInfo(a).Type);

        // A sort step of a chain handed a comparer (`OrderBy(x => x.hp, comparer)`), no comparer of text: what to write
        // instead, a copy of the rows sorted in that order, which `Sort` writes (an `OrderBy` keeps equal keys in the
        // order they came, as Purr's sort does).
        string ChainComparerRefused(InvocationExpressionSyntax step, string name)
        {
            var argument = step.ArgumentList.Arguments[1].Expression;
            var type = model.GetTypeInfo(argument).Type;
            var rows = step.Expression is MemberAccessExpressionSyntax on ? on.Expression : null;
            var key = Strip(step.ArgumentList.Arguments[0].Expression) as LambdaExpressionSyntax;
            bool whole = key != null && ParameterOf(key, model) is IParameterSymbol p && LambdaBody(key) is ExpressionSyntax body
                && model.GetSymbolInfo(Strip(body)).Symbol is IParameterSymbol same && Same(same, p);
            bool first = name is "OrderBy" or "OrderByDescending" && rows != null;
            bool own = whole && first && name == "OrderBy" && argument is BaseObjectCreationExpressionSyntax && GameComparer(type, ElementOf(model.GetTypeInfo(rows).Type)) != null;
            string copy = "var sorted = " + (first ? Short(rows) : "items") + ".ToList(); ";
            string sorted = own ? $"`{copy}sorted.Sort({Short(argument)});`"
                : $"`{copy}sorted.Sort((a, b) => ...);`";
            return $"`{name}` can't use `{Short(argument)}` in simulated code. Sort a copy instead: {sorted}";
        }
    }
}
