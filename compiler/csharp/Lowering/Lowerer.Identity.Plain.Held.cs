// An object of the match's that plain C# holds in a local and changes: `if (guard.mood is Angry angry) angry.level = 9;`,
// `var item = guard.bag[0]; item.count = 3;`, `foreach (var item in guard.bag) item.Use();`, and what an
// [OnChanged(...), Local] handler is handed. In C# that changes the guard's own object. The one plain C# has is made of
// the match's values, so the match never hears of it: said as a write of the field itself is (Identity.cs, PlainWrites).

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
        // (`names`: those of the file that are spelled as state is. No static of the match's holds an object)
        void PlainHeldWrites(SyntaxNode body, CachedModel m, IMethodSymbol method, string name, HashSet<string> state, SimpleNameSyntax[] names)
        {
            if (IsNumbered(method))
                return;
            var from = new Dictionary<ISymbol, ExpressionSyntax>(SymbolEqualityComparer.Default); // null for a handler's `was` and `now`
            var spelled = new HashSet<string>(StringComparer.Ordinal);
            var changed = ChangedField(method);
            foreach (var parameter in method.Parameters)
                if (changed != null && IsDataClass(parameter.Type) && spelled.Add(parameter.Name))
                    from[parameter] = null;
            bool held(SyntaxNode code) => spelled.Count > 0 && code.DescendantNodesAndSelf().Any(node => node is IdentifierNameSyntax id && spelled.Contains(id.Identifier.ValueText));
            if (changed == null && names.In(body).Count == 0)
                return;
            foreach (var node in body.UnderOf<VariableDeclaratorSyntax, SingleVariableDesignationSyntax, ForEachStatementSyntax, ParameterSyntax>())
                if (ObjectFrom(node, m) is ExpressionSyntax source && (names.In(source).Count > 0 || held(source)) && m.GetDeclaredSymbol(node) is ISymbol local)
                {
                    from[local] = source;
                    spelled.Add(local.Name);
                }
            if (from.Count == 0)
                return;
            // One set to another object since may hold that one: nothing is said of it
            var targets = Writes(body, asked: held).ToList();
            foreach (var target in targets)
                if (!IsHanded(target) && Strip(target) is IdentifierNameSyntax set && m.GetSymbolInfo(set).Symbol is ISymbol again)
                    from.Remove(again);
            foreach (var target in targets.Concat(ChangedByCalls(body, m, held)))
                if (HeldState(target, m, state, from, changed, out string by) is ISymbol symbol)
                    PlainWritten(target, symbol, method, name, by);
        }

        // The field of the match's whose object a write changes through a local, `by`; null for any other write
        ISymbol HeldState(ExpressionSyntax target, CachedModel m, HashSet<string> state, Dictionary<ISymbol, ExpressionSyntax> from, ISymbol changed, out string by)
        {
            by = null;
            bool within = false; // Whether an object is on the way to what is written: a struct's own field is the local's alone
            var said = Strip(target);
            for (var e = said; e != null; e = HolderOf(e, m))
            {
                within |= (e != said || target.Parent is not AssignmentExpressionSyntax) && IsDataClass(m.GetTypeInfo(e).Type);
                while (e is IdentifierNameSyntax id && m.GetSymbolInfo(id).Symbol is ISymbol local && from.TryGetValue(local, out var source))
                {
                    if (!within)
                        return null;
                    by ??= local.Name;
                    if (source == null)
                        return changed;
                    e = Strip(source);
                }
                var named = e as IdentifierNameSyntax ?? (e as MemberAccessExpressionSyntax)?.Name ?? (e as MemberBindingExpressionSyntax)?.Name;
                if (named != null && state.Contains(named.Identifier.ValueText) && m.GetSymbolInfo(named).Symbol is ISymbol symbol && IsMatchField(symbol))
                    return by == null ? null : symbol; // (one with no local is said already)
            }
            return null;
        }

        // What an object is read from, one step out: `guard.bag` of `guard.bag[0]`, of `guard.bag.First(...)` and of `guard.bag?[0]`
        ExpressionSyntax HolderOf(ExpressionSyntax e, CachedModel m)
        {
            ExpressionSyntax reached(ExpressionSyntax on)
            {
                var type = on == null ? null : m.GetTypeInfo(on).Type;
                return type != null && (type.IsValueType || IsDataClass(type) || IsCollection(type)) ? Strip(on) : null;
            }
            switch (e)
            {
                case CastExpressionSyntax cast: return Strip(cast.Expression);
                case BinaryExpressionSyntax binary when binary.IsKind(SyntaxKind.AsExpression): return Strip(binary.Left);
                case ConditionalAccessExpressionSyntax whole: return Strip(whole.WhenNotNull);
                case MemberAccessExpressionSyntax _:
                case MemberBindingExpressionSyntax _: return reached(ReceiverOf(e));
                case ElementAccessExpressionSyntax element: return Strip(element.Expression);
                case ElementBindingExpressionSyntax _: return Strip(AskedOf(e));
                case InvocationExpressionSyntax call when Picks(call, m): return Strip(ReceiverOf(call));
                default: return null;
            }
        }

        // Whether a call is one of .NET's that hands on items its collection has, and makes none
        static bool Picks(InvocationExpressionSyntax call, CachedModel m) =>
            CalledName(call) is string named && PicksItem.Contains(named) && ReceiverOf(call) is ExpressionSyntax on && IsCollection(m.GetTypeInfo(on).Type)
            && (m.GetSymbolInfo(call).Symbol?.ContainingNamespace?.ToDisplayString() ?? "").StartsWith("System", StringComparison.Ordinal);

        static readonly HashSet<string> PicksItem = new HashSet<string>(StringComparer.Ordinal)
        {
            "First", "FirstOrDefault", "Last", "LastOrDefault", "Single", "SingleOrDefault", "ElementAt", "ElementAtOrDefault", "Find", "FindLast", "FindAll", "Peek", "GetValueOrDefault",
            "Where", "OrderBy", "OrderByDescending", "ThenBy", "ThenByDescending", "Reverse", "Skip", "Take", "SkipWhile", "TakeWhile", "ToList", "ToArray", "AsEnumerable", "MinBy", "MaxBy",
            "ForEach", "TryGetValue", "TryPeek",
        };

        // What a local is made of where it is declared: `var item = <this>`, `<this> is Angry angry`, a case of a switch,
        // `foreach (var item in <this>)`, `<this>.TryGetValue(key, out var item)` and `<this>.ForEach(item => ...)`
        static ExpressionSyntax ObjectFrom(SyntaxNode declared, CachedModel m)
        {
            if (declared is VariableDeclaratorSyntax made)
                return made.Initializer?.Value;
            if (declared is ForEachStatementSyntax each)
                return each.Expression;
            for (var at = declared.Parent; at != null; at = at.Parent)
                switch (at)
                {
                    case IsPatternExpressionSyntax asked: return asked.Expression;
                    case SwitchExpressionSyntax chosen: return chosen.GoverningExpression;
                    case SwitchStatementSyntax chosen: return chosen.Expression;
                    case ForEachVariableStatementSyntax apart: return apart.Expression;
                    case InvocationExpressionSyntax call: return Picks(call, m) ? ReceiverOf(call) : null;
                    case SwitchSectionSyntax _: continue;
                    case StatementSyntax _: return null;
                    case MemberDeclarationSyntax _: return null;
                }
            return null;
        }

        // The field an [OnChanged(nameof(field)), Local] method, which is plain C#, is told of
        ISymbol ChangedField(IMethodSymbol method) =>
            MovedToPlain(method) && Attribute(method, "OnChanged") is AttributeData heard && heard.ConstructorArguments.Length > 0 && heard.ConstructorArguments[0].Value is string field
                ? method.ContainingType.GetMembers(field).FirstOrDefault(member => member is IFieldSymbol || member is IPropertySymbol) : null;
    }
}
