// An object of a list that may not be there, asked for the short ways C# has:
//
//     n = items.Find(i => i.id == id)?.count ?? 0;
//     if (turn > 2 && items.Find(i => i.id == id) is { count: > 0 } it) it.count--;
//     Item Named(int id) { foreach (var i in items) if (i.id == id) return i; return null; }
//     Named(3).count++;
//
// Each is read as the search kept in a local and tested for null (Lowerer.Data.Found.cs), one step at a time:
//
//     var found = items.Find(i => i.id == id);  n = (found != null ? found.count : 0);
//     if (turn > 2) { var it = items.Find(i => i.id == id); if (it != null && it.count is > 0) it.count--; }
//     int Named_At(int id) { foreach (var i in items) if (i.id == id) return items.IndexOf(i); return -1; }
//     var found = items.ElementAtOrDefault(Named_At(3));  found.count++;
//

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // (Twice: a method that asks another for its element)
        static SentMessages ElementsAsNumbers(Reading reading) =>
            DataPass(reading, n => n is InvocationExpressionSyntax || n is ReturnStatementSyntax || n is MemberAccessExpressionSyntax || n is AssignmentExpressionSyntax || n is PostfixUnaryExpressionSyntax, (planner, member, change) => planner.ElementCalls(member, change), changed: false, properties: (planner, property, change) => planner.ElementTwins(property, change));

        static SentMessages NoneAsTests(Reading reading) =>
            DataPass(reading, n => n is ConditionalAccessExpressionSyntax || n is IsPatternExpressionSyntax || n is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax }
                || n is ParenthesizedExpressionSyntax { Expression: ConditionalExpressionSyntax or SwitchExpressionSyntax }, (planner, member, change) => planner.NoneTests(member, change), changed: false);

        // ---- A method that gives a list's element, or none ----

        sealed class ElementMethod
        {
            public string List;                         // Its list, after what the method is called on or the parameter
            public ISymbol Holder;                      // The list's field
            public ElementAccessExpressionSyntax Place; // What a property is short for: `Slot Current => slots[selected];`
            public int Parameter = -1;                  // The parameter the list is of; -1 for the object's own
            public readonly List<(ExpressionSyntax At, Rewrite By)> Gives = new List<(ExpressionSyntax, Rewrite)>();
        }

        readonly Dictionary<ISymbol, ElementMethod> elementMethods = new Dictionary<ISymbol, ElementMethod>(SymbolEqualityComparer.Default);

        const string NumberSuffix = "_At";

        ElementMethod ElementOf(ISymbol member)
        {
            member = member?.OriginalDefinition;
            if (member is IPropertySymbol { GetMethod: not null, SetMethod: null, IsIndexer: false, IsStatic: false } gives && !IsAutoProperty(gives) && IsDataClass(gives.Type))
            {
                member = gives;
            }
            else if (!(member is IMethodSymbol method) || !IsDataClass(method.ReturnType) || method.MethodKind != MethodKind.Ordinary || method.IsGenericMethod || method.ReducedFrom != null
                || method.Parameters.Any(p => p.RefKind != RefKind.None || p.IsParams))
                return null;
            if (member.IsAbstract || member.IsVirtual || member.IsOverride || member.DeclaringSyntaxReferences.Length != 1)
                return null;
            if (elementMethods.TryGetValue(member, out var known))
                return known;
            elementMethods[member] = null; // (one that asks itself)
            var d = member.DeclaringSyntaxReferences[0].GetSyntax() as MemberDeclarationSyntax;
            var (arrow, block) = CodeOf(d);
            // (It is written again on one line)
            if (arrow == null && block == null || IsGenerated(member) || d.ContainsDirectives || d.DescendantTokens().Any(t => t.Text.IndexOf('\n') >= 0))
                return null;
            var saved = model;
            model = ModelOf(d.SyntaxTree);
            try
            {
                var of = new ElementMethod();
                ExpressionSyntax list = null;
                var given = arrow != null ? new List<ExpressionSyntax> { arrow.Expression }
                    : block.DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax)).OfType<ReturnStatementSyntax>().Select(r => r.Expression).ToList();
                if (given.Count == 0 || given.Any(e => e == null || !ElementGiven(e, of, ref list)) || list == null)
                    return null;
                // (Where two names are one object, one that always gives an object gives that: Lowerer.Sharing.cs)
                if (SayCopies && !given.Any(MayGiveNone))
                    return null;
                // The list is named by who calls: a field of the object's, or of one handed over
                var parts = Chain(list).ToList();
                if (parts.Any(p => p is ElementAccessExpressionSyntax) || !IsCollection(model.GetTypeInfo(list).Type, "List") && !IsArray(list))
                    return null;
                var first = parts.Last() is ThisExpressionSyntax ? parts[parts.Count - 2] : parts.Last();
                of.Holder = model.GetSymbolInfo(parts[0]).Symbol;
                var from = model.GetSymbolInfo(first).Symbol;
                if (from is IParameterSymbol p && !Writes(d).Any(w => Strip(w) is IdentifierNameSyntax to && Same(model.GetSymbolInfo(to).Symbol, p)))
                {
                    of.Parameter = p.Ordinal;
                    of.List = list.ToString().Substring(first.ToString().Length);
                }
                else if ((from is IFieldSymbol || from is IPropertySymbol) && !from.IsStatic && !member.IsStatic)
                    of.List = "." + (parts.Last() is ThisExpressionSyntax ? list.ToString().Substring(5) : list.ToString());
                else
                    return null;
                of.Place = arrow != null && member is IPropertySymbol && Strip(arrow.Expression) is ElementAccessExpressionSyntax at && IsPlace(at) && Calm(at) && IsPlainIndex(at) ? at : null;
                return elementMethods[member] = of;
            }
            finally
            {
                model = saved;
            }
        }

        // The lines of a method or a property's `get`: what it `=>` gives, or its block.
        static (ArrowExpressionClauseSyntax Arrow, BlockSyntax Block) CodeOf(MemberDeclarationSyntax d) => d switch
        {
            MethodDeclarationSyntax m => (m.ExpressionBody, m.Body),
            PropertyDeclarationSyntax { ExpressionBody: not null } p => (p.ExpressionBody, null),
            PropertyDeclarationSyntax { AccessorList: { Accessors: { Count: 1 } gets } } => (gets[0].ExpressionBody, gets[0].Body),
            _ => (null, null),
        };

        // Whether what a method gives can be no object: a null, or a search that may find none
        bool MayGiveNone(ExpressionSyntax e)
        {
            var value = Strip(e);
            if (value is ConditionalExpressionSyntax either)
                return MayGiveNone(either.WhenTrue) || MayGiveNone(either.WhenFalse);
            var symbol = model.GetSymbolInfo(value).Symbol;
            return IsNull(value) || value.IsKind(SyntaxKind.DefaultLiteralExpression) || symbol is ILocalSymbol local && IsFound(local)
                || symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } } search && (search.Name == "Find" || search.Name == "FindLast" || search.Name.EndsWith("OrDefault", StringComparison.Ordinal))
                || symbol != null && ElementOf(symbol) != null;
        }

        // What a method gives, as the number of it in its list. False where it is no element of the one list, or none.
        bool ElementGiven(ExpressionSyntax e, ElementMethod of, ref ExpressionSyntax list)
        {
            var given = new Rewrite(e.Span);
            if (!ElementNumber(e, given, ref list))
                return false;
            of.Gives.Add((e, given));
            return true;
        }

        bool ElementNumber(ExpressionSyntax e, Rewrite by, ref ExpressionSyntax list)
        {
            var value = Strip(e);
            if (IsNull(value) || value.IsKind(SyntaxKind.DefaultLiteralExpression))
            {
                by.Write("-1", e.Span);
                return true;
            }
            if (value is ConditionalExpressionSyntax either)
            {
                by.Write("(").Copy(either.Condition.Span).Write(" ? ");
                if (!ElementNumber(either.WhenTrue, by, ref list))
                    return false;
                by.Write(" : ");
                bool other = ElementNumber(either.WhenFalse, by, ref list);
                by.Write(")");
                return other;
            }
            ExpressionSyntax of = null;
            if (value is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1 && !Strip(element.ArgumentList.Arguments[0].Expression).IsKind(SyntaxKind.IndexExpression))
            {
                of = Strip(element.Expression);
                by.Copy(element.ArgumentList.Arguments[0].Expression.Span);
            }
            else if (value is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local)
            {
                of = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop ? LoopedPlace(loop, model) : FoundList(local, model);
                if (of != null)
                    by.Write(AskingPlace(of).Before).Copy(id.Span).Write(AskingPlace(of).After);
            }
            else if (FoundCall(value) is FoundSearch search)
            {
                of = search.List;
                var call = (InvocationExpressionSyntax)value;
                if (search.Index != null)
                    by.Copy(search.Index.Span);
                else if (search.Keys.Count == 0 && !search.Last && search.Tests.Count == 1 && Strip(((MemberAccessExpressionSyntax)call.Expression).Expression) == of && IsCollection(model.GetTypeInfo(of).Type, "List"))
                    by.Copy(of.Span).Write(".FindIndex(").Copy(call.ArgumentList.Arguments[0].Span).Write(")");
                else if (value == Strip(e) && (e.Parent is ReturnStatementSyntax || e.Parent is ArrowExpressionClauseSyntax))
                    by.Write(KeptSearch).Copy(e.Span);        // (a line before it: ElementTwin)
                else
                    return false;
            }
            else if (value is InvocationExpressionSyntax asked && asked.Expression is IdentifierNameSyntax called && model.GetSymbolInfo(asked).Symbol is IMethodSymbol method && ElementOf(method) is ElementMethod { Parameter: -1 } next)
            {
                of = SyntaxFactory.ParseExpression("this" + next.List);
                by.Write(called.Identifier.ValueText + NumberSuffix, called.Span).Copy(asked.ArgumentList.Span);
                // (Compared by its text: it is written here)
                if (list != null)
                    return ("this" + next.List) == (list is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax } ? list.ToString() : "this." + list);
                return false;
            }
            if (of == null || list != null && !SamePlace(list, of))
                return false;
            list ??= of;
            return true;
        }

        void ElementTwins(MemberDeclarationSyntax member, Action<Rewrite> change)
        {
            if (!(model.GetDeclaredSymbol(member) is ISymbol own) || !(ElementOf(own) is ElementMethod mine) || own.ContainingType.GetMembers(own.Name + NumberSuffix).Any() || !ElementAsked(own, out bool outside))
                return;
            if (mine.Place == null)
                change(ElementTwin(member, mine));
            if (!outside)
                return;
            // (Its list is named where it is called from)
            var named = mine.Place == null ? new[] { mine.Holder } : mine.Place.Under<SimpleNameSyntax>().Select(n => model.GetSymbolInfo(n).Symbol).Where(n => n is IFieldSymbol || n is IPropertySymbol);
            foreach (var field in named)
            {
                if (!(field.DeclaredAccessibility is Accessibility.Private or Accessibility.Protected) || !(field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax().FirstAncestorOrSelf<MemberDeclarationSyntax>() is MemberDeclarationSyntax holder) || holder.SyntaxTree != member.SyntaxTree || !elementWidened.Add(holder))
                    continue;
                var hidden = holder.Modifiers.FirstOrDefault(t => t.IsKind(SyntaxKind.PrivateKeyword) || t.IsKind(SyntaxKind.ProtectedKeyword));
                int at = holder.Modifiers.Count > 0 ? holder.Modifiers[0].SpanStart : holder is BaseFieldDeclarationSyntax of ? of.Declaration.SpanStart : ((PropertyDeclarationSyntax)holder).Type.SpanStart;
                change(hidden.IsKind(SyntaxKind.None) ? new Rewrite(new TextSpan(at, 0), "internal ") : new Rewrite(hidden.Span, "internal"));
            }
        }

        readonly HashSet<SyntaxNode> elementWidened = new HashSet<SyntaxNode>();

        void ElementCalls(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            ElementTwins(member, change);
            foreach (var name in member.Under<IdentifierNameSyntax>())
            {
                var whole = name.Parent is MemberAccessExpressionSyntax on && on.Name == name ? on : (ExpressionSyntax)name;
                if (whole.Parent is InvocationExpressionSyntax call && call.Expression == whole)
                {
                    if (call.Parent is ExpressionStatementSyntax || model.GetTypeInfo(call).Type is ITypeSymbol gives && !IsChanged(gives) && !AskedForNone(call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !(ElementOf(method) is ElementMethod of) || Same(method.OriginalDefinition, model.GetDeclaredSymbol(member)) || !(ElementPlace(whole, call, of) is string list)
                        || call.ArgumentList.Under<IdentifierNameSyntax>().Any(inner => ElementOf(model.GetSymbolInfo(inner).Symbol) != null))
                        continue;
                    change(new Rewrite(new TextSpan(call.SpanStart, 0)).Write(list + ".ElementAtOrDefault("));
                    change(new Rewrite(name.Span).Write(name.Identifier.ValueText + NumberSuffix, name.Span));
                    change(new Rewrite(new TextSpan(call.Span.End, 0), ")"));
                }
                else if (!(name.Parent is NameColonSyntax || name.Parent is AssignmentExpressionSyntax { Parent: InitializerExpressionSyntax } made && made.Left == name) && model.GetSymbolInfo(name).Symbol is IPropertySymbol property && IsChanged(property.Type) && ElementOf(property) is ElementMethod shows
                    && ElementPlace(whole, null, shows) is string of)
                {
                    string from = of.Substring(0, of.Length - shows.List.Length);
                    change(shows.Place != null ? new Rewrite(whole.Span).Write(PlaceFrom(shows.Place, from), name.Span)
                        : new Rewrite(whole.Span).Write(of + ".ElementAtOrDefault(" + from + ".").Write(name.Identifier.ValueText + NumberSuffix, name.Span).Write("())"));
                }
            }
        }

        // Whether what a call gives is asked if it is there: the call, or the local it is kept in.
        bool AskedForNone(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent switch
            {
                ConditionalAccessExpressionSyntax or IsPatternExpressionSyntax => true,
                BinaryExpressionSyntax b => IsNull(b.Left) || IsNull(b.Right) || b.IsKind(SyntaxKind.CoalesceExpression),
                EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax v } => model.GetDeclaredSymbol(v) is ILocalSymbol local && (Reassigned(local) || NamesOf(local, v).Any(AskedForNone)),
                AssignmentExpressionSyntax set => set.Right == at,
                _ => false,
            };
        }

        // The place a property of the object's gives, as one who holds the object at `from` names it.
        string PlaceFrom(ExpressionSyntax place, string from)
        {
            var saved = model;
            model = ModelOf(place.SyntaxTree);
            try
            {
                return place.ReplaceNodes(place.Under<ExpressionSyntax>().Where(e => e is ThisExpressionSyntax || e is IdentifierNameSyntax id && !(e.Parent is MemberAccessExpressionSyntax read && read.Name == e) && model.GetSymbolInfo(id).Symbol is ISymbol s && (s is IFieldSymbol || s is IPropertySymbol) && !s.IsStatic),
                    (e, _) => SyntaxFactory.ParseExpression(e is ThisExpressionSyntax ? from : from + "." + e).WithTriviaFrom(e)).ToString();
            }
            finally
            {
                model = saved;
            }
        }

        // The list of what a call or a property gives, as the calling code names it. Null where it can't.
        string ElementPlace(ExpressionSyntax asked, InvocationExpressionSyntax call, ElementMethod of)
        {
            var named = of.Parameter < 0 ? (asked as MemberAccessExpressionSyntax)?.Expression
                : call.ArgumentList.Arguments.Count > of.Parameter && call.ArgumentList.Arguments.All(a => a.NameColon == null) ? call.ArgumentList.Arguments[of.Parameter].Expression : null;
            if (named == null)
                return of.Parameter < 0 && asked is IdentifierNameSyntax ? "this" + of.List : null;
            named = Strip(named);
            return named is ThisExpressionSyntax || IsPlace(named) && Calm(named) && IsPlainIndex(named) ? named + of.List : null;
        }

        // Whether every use of a method or a property is read as one of its number: nothing is written of it then.
        bool IsNumbered(ISymbol member)
        {
            var type = (member as IMethodSymbol)?.ReturnType ?? (member as IPropertySymbol)?.Type;
            if (type == null || sentMessages == null || !IsDataClass(type) || !(member is IPropertySymbol { GetMethod: not null, SetMethod: null } shown && !IsAutoProperty(shown) && IsChanged(type) || member.ContainingType.GetMembers(member.Name + NumberSuffix).Any(twin => sentMessages.Trees.ContainsKey(twin.DeclaringSyntaxReferences[0].SyntaxTree))))
                return false;
            // (What the simulation can't reach is let go first: of a common name that is most of the assembly, and a
            // name is bound with the whole method it is in)
            return !GameTreesOf(member).Select(ModelOf).Any(m => m.Named(member.Name).OfType<IdentifierNameSyntax>().Any(name => SimulationMay(name) && Same(m.GetSymbolInfo(name).Symbol?.OriginalDefinition, member.OriginalDefinition)));
        }

        // Whether anything uses it, and whether another class does.
        bool ElementAsked(ISymbol member, out bool outside)
        {
            outside = false;
            bool asked = false;
            foreach (var m in GameTreesOf(member).Select(ModelOf))
                foreach (var name in m.Named(member.Name).OfType<IdentifierNameSyntax>())
                {
                    if (!Same(m.GetSymbolInfo(name).Symbol?.OriginalDefinition, member))
                        continue;
                    asked = true;
                    if (name.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault() is TypeDeclarationSyntax type && !Same(m.GetDeclaredSymbol(type), member.ContainingType))
                        return outside = true;
                }
            return asked;
        }

        // `Item Named(int id) {...}` with its number beside it: `int Named_At(int id) {...}`.
        Rewrite ElementTwin(MemberDeclarationSyntax d, ElementMethod of)
        {
            var twin = new Rewrite(new TextSpan(d.Span.End, 0)) { OneLine = true };
            var name = d is MethodDeclarationSyntax m ? m.Identifier : ((PropertyDeclarationSyntax)d).Identifier;
            twin.Write((d.Modifiers.Any(SyntaxKind.StaticKeyword) ? " internal static int " : " internal int ") + name.ValueText + NumberSuffix, name.Span);
            if (d is MethodDeclarationSyntax asked)
                twin.Copy(asked.ParameterList.Span).Write(" ");
            else
                twin.Write("() ");
            // (A search is kept in a line of its own, and its number asked)
            Rewrite written(ExpressionSyntax e, Rewrite by, SyntaxNode line)
            {
                if (by.Pieces[0].Text != KeptSearch)
                    return by;
                var list = Strip(e);
                while (list is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on })
                    list = Strip(on.Expression);
                return new Rewrite(line.Span).Write("{ var found = ").Copy(e.Span).Write("; return " + AskingPlace(list).Before + "found" + AskingPlace(list).After + "; }");
            }
            var (arrow, block) = CodeOf(d);
            if (arrow != null)
            {
                var by = written(of.Gives[0].At, of.Gives[0].By, arrow);
                bool lines = by.At == arrow.Span;
                if (!lines)
                    twin.Write("=> ");
                twin.Pieces.AddRange(by.Pieces);
                if (!lines)
                    twin.Write(";");
                return twin;
            }
            CopyWith(twin, block.Span, of.Gives.Select(g => written(g.At, g.By, g.At.Parent)).ToList());
            return twin;
        }

        const string KeptSearch = "\u0001";

        // ---- `?.`, `is { }`, and a search used where it stands ----

        void NoneTests(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            var done = new HashSet<SyntaxNode>();
            // What each `it?.count ?? 0` of a line took: such a one changes nothing around it, so a line can have several at once
            var apart = new Dictionary<SyntaxNode, List<TextSpan>>();
            foreach (var node in member.Under<ExpressionSyntax>())
            {
                if (!(node is ConditionalAccessExpressionSyntax || node is IsPatternExpressionSyntax || node is InvocationExpressionSyntax || node is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.CoalesceExpression } || node is ParenthesizedExpressionSyntax { Expression: ConditionalExpressionSyntax or SwitchExpressionSyntax })
                    || done.Contains(node.FirstAncestorOrSelf<StatementSyntax>() ?? (SyntaxNode)member) || node.Ancestors().TakeWhile(a => !(a is StatementSyntax) && a != member).Any(a => a is AnonymousFunctionExpressionSyntax))
                    continue;
                // (`int HpOf(Unit u) => u?.hp ?? 0;` has no line to keep a search before, and needs none)
                var s = node.FirstAncestorOrSelf<StatementSyntax>();
                if (s == null && !(Strip((node as ConditionalAccessExpressionSyntax)?.Expression ?? (node as IsPatternExpressionSyntax)?.Expression ?? node) is IdentifierNameSyntax given && model.GetSymbolInfo(given).Symbol is IParameterSymbol))
                    continue;
                var changes = new List<Rewrite>();
                bool alone = node is ConditionalAccessExpressionSyntax { Parent: not ExpressionStatementSyntax } && Strip(((ConditionalAccessExpressionSyntax)node).Expression) is IdentifierNameSyntax;
                if (apart.TryGetValue(s ?? (SyntaxNode)member, out var taken) && !alone || !NoneTest(node, s, changes))
                    continue;
                var takes = TextSpan.FromBounds(changes.Min(r => r.At.Start), changes.Max(r => r.At.End));
                if (taken != null && taken.Any(t => t.IntersectsWith(takes)))
                    continue; // (one in another: the next time round)
                if (!alone)
                    done.Add(s ?? (SyntaxNode)member);
                else if (taken != null)
                    taken.Add(takes);
                else
                    apart[s ?? (SyntaxNode)member] = new List<TextSpan> { takes };
                foreach (var r in changes)
                    change(r);
            }
        }

        bool IsElement(ExpressionSyntax e) => model.GetTypeInfo(e).Type is INamedTypeSymbol type && IsDataClass(type);

        // Whether a name is one a test for `null` is written of: a local, or what a method was handed (Lowerer.ReadAs.There.cs).
        bool AsksByName(IdentifierNameSyntax id) =>
            model.GetSymbolInfo(id).Symbol is ISymbol named && (named is ILocalSymbol || named is IParameterSymbol p && (AskedParameters().ContainsKey(p.OriginalDefinition) || IsHandedOver(p)));

        // One step for one statement. False where the expression is none of these.
        bool NoneTest(ExpressionSyntax node, StatementSyntax s, List<Rewrite> changes)
        {
            switch (node)
            {
                case ConditionalAccessExpressionSyntax asked when IsElement(asked.Expression):
                    if (FoundCall(asked.Expression) != null || Strip(asked.Expression) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GetValueOrDefault" } } } kept } && MapValue(kept.Expression) != null)
                        return Kept(asked.Expression, s, null, changes);
                    return Strip(asked.Expression) is IdentifierNameSyntax id && AsksByName(id) && (NoneCounted(asked, id.Identifier.ValueText, changes) || NoneAsked(asked, id.Identifier.ValueText, s, changes));
                case IsPatternExpressionSyntax asked when IsElement(asked.Expression) && NoneAsked(asked.Pattern, out var named, out bool not, out var test) && (named != null || test.Pieces.Count > 0 || FoundCall(asked.Expression) != null):
                {
                    string name = named?.Identifier.ValueText;
                    if (name == null && Strip(asked.Expression) is IdentifierNameSyntax local && AsksByName(local))
                        name = local.Identifier.ValueText;
                    else if (s == null)
                        return false;
                    else if (FoundCall(asked.Expression) == null && !(Strip(asked.Expression) is IdentifierNameSyntax other && model.GetSymbolInfo(other).Symbol is ILocalSymbol from && FoundList(from, model) != null))
                        return false;
                    else
                        return Kept(asked.Expression, s, name, changes, asked, not, test);
                    changes.Add(Tested(asked.Span, name, not, test));
                    return true;
                }
                case BinaryExpressionSyntax either when IsElement(either.Left) && FoundCall(either.Left) != null:
                    // `var it = items.Find(...) ?? items[0];`
                    if (!(either.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: VariableDeclarationSyntax { Variables: { Count: 1 } } } v }) || !(s is LocalDeclarationStatementSyntax && (s.Parent is BlockSyntax || s.Parent is SwitchSectionSyntax)))
                        return false;
                    changes.Add(new Rewrite(TextSpan.FromBounds(either.Left.Span.End, s.Span.End)).Write("; if (" + v.Identifier.ValueText + " == null) " + v.Identifier.ValueText + " = ").Copy(either.Right.Span).Write(";"));
                    return true;
                // `stocks.TryGetValue(Pick(), out var stock)`: the key is worked out once
                case InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GetValueOrDefault" or "TryGetValue" } } } of } keyed when keyed.ArgumentList.Arguments.Count > 0 && MapValue(of.Expression) is ITypeSymbol stored && (IsShared(stored) || IsChanged(stored))
                    && !(Calm(keyed.ArgumentList.Arguments[0].Expression) && IsPlainIndex(keyed.ArgumentList.Arguments[0].Expression)):
                    return Kept(keyed.ArgumentList.Arguments[0].Expression, s, FoundName(s, "key"), changes);
                case InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GetValueOrDefault" } } } on } asked when asked.ArgumentList.Arguments.Count == 1 && MapValue(on.Expression) is INamedTypeSymbol value && IsDataClass(value):
                    return NoneKept(asked, on, s, changes);
                case InvocationExpressionSyntax call when FoundCall(call) is FoundSearch search && IsElement(call):
                {
                    // `top.First().count++` of a list of the code's own: `top[0].count++`
                    if (search.List is IdentifierNameSyntax held && model.GetSymbolInfo(held).Symbol is ILocalSymbol && call.ArgumentList.Arguments.Count == 0 && search.Tests.Count + search.Keys.Count == 0
                        && call.Parent is MemberAccessExpressionSyntax && ((MemberAccessExpressionSyntax)call.Expression).Name.Identifier.ValueText is "First" or "Last" && IsCollection(model.GetTypeInfo(held).Type, "List") && IsChanged(model.GetTypeInfo(call).Type))
                    {
                        changes.Add(new Rewrite(call.Span).Copy(held.Span).Write(search.Last ? "[" + held + ".Count - 1]" : "[0]"));
                        return true;
                    }
                    SyntaxNode at = call;
                    while (at.Parent is ParenthesizedExpressionSyntax)
                        at = at.Parent;
                    if (at.Parent is EqualsValueClauseSyntax || at.Parent is AssignmentExpressionSyntax set && set.Right == at && Strip(set.Left) is IdentifierNameSyntax to && model.GetSymbolInfo(to).Symbol is ILocalSymbol)
                        return false;
                    bool tested = at.Parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (IsNull(b.Left) || IsNull(b.Right));
                    if (!tested && search.Index == null && !UsesWithin(s, call))
                        return false;
                    if (Kept(call, s, null, changes))
                        return true;
                    // Only read, after what may change it: read in its turn
                    if (search.Index == null || tested || !(at.Parent is MemberAccessExpressionSyntax))
                        return false;
                    changes.Add(new Rewrite(TextSpan.FromBounds(search.List.Span.End, search.Index.SpanStart), "["));
                    changes.Add(new Rewrite(TextSpan.FromBounds(search.Index.Span.End, call.Span.End), "]"));
                    return true;
                }
                // `(turn > 2 ? bag[1] : bag[0]).gem.level++`
                case ParenthesizedExpressionSyntax { Expression: ConditionalExpressionSyntax or SwitchExpressionSyntax } picked when IsElement(picked.Expression) && UsesWithin(s, picked.Expression):
                    return Kept(picked, s, null, changes);
            }
            return false;
        }

        // `var stock = stocks.GetValueOrDefault(id); if (stock != null) ...`: `bool stockIs = stocks.TryGetValue(id, out
        // var stock); if (stockIs) ...`, once nothing asks it with a `?.` any more.
        bool NoneKept(InvocationExpressionSyntax call, MemberAccessExpressionSyntax on, StatementSyntax s, List<Rewrite> changes)
        {
            if (!(call.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: VariableDeclarationSyntax { Variables: { Count: 1 }, Parent: LocalDeclarationStatementSyntax } declares } v }) || !(model.GetDeclaredSymbol(v) is ILocalSymbol local))
                return false;
            string name = local.Name, kept = FoundName(s, name + "Is");
            var set = NamesOf(local, v).Where(id => id.Parent is AssignmentExpressionSyntax a && a.Left == id).ToList();
            var tests = new List<Rewrite>();
            foreach (var id in NamesOf(local, v))
            {
                SyntaxNode at = id;
                while (at.Parent is ParenthesizedExpressionSyntax)
                    at = at.Parent;
                bool? none = at.Parent switch
                {
                    BinaryExpressionSyntax b when (IsNull(b.Left) || IsNull(b.Right)) && b.IsKind(SyntaxKind.EqualsExpression) => true,
                    BinaryExpressionSyntax b when (IsNull(b.Left) || IsNull(b.Right)) && b.IsKind(SyntaxKind.NotEqualsExpression) => false,
                    IsPatternExpressionSyntax { Pattern: ConstantPatternSyntax c } when IsNull(c.Expression) => true,
                    IsPatternExpressionSyntax { Pattern: UnaryPatternSyntax { Pattern: ConstantPatternSyntax c } } when IsNull(c.Expression) => false,
                    _ => null,
                };
                if (at.Parent is ConditionalAccessExpressionSyntax || none == null && at.Parent is IsPatternExpressionSyntax || at.Parent is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.CoalesceExpression })
                    return false;
                if (none == null)
                    continue;
                // (Given one since: it is there, whatever the key had)
                if (set.Any(given => given.SpanStart < id.SpanStart))
                    return false;
                tests.Add(new Rewrite(at.Parent.Span).Write((none == true ? "!" : "") + kept, at.Parent.Span));
            }
            if (tests.Count == 0 && !IsChanged(local.Type))
                return false;
            changes.Add(new Rewrite(TextSpan.FromBounds(declares.SpanStart, on.Expression.SpanStart)).Write(tests.Count == 0 ? "" : "bool " + kept + " = "));
            changes.Add(new Rewrite(on.Name.Span).Write("TryGetValue", on.Name.Span));
            changes.Add(new Rewrite(new TextSpan(call.ArgumentList.CloseParenToken.SpanStart, 0)).Write(", out var ").Write(name, v.Identifier.Span));
            changes.AddRange(tests);
            return true;
        }

        // Whether a line changes, names or hands on what is in the element `found` is (`var gem = bag.Find(...).gem;`,
        // `Raise(bag.Find(...).gem);`): the element is named first, so it is what is in the list and not in a copy of it.
        bool UsesWithin(StatementSyntax s, ExpressionSyntax found)
        {
            if (!IsChanged(model.GetTypeInfo(found).Type))
                return false;
            ExpressionSyntax at = found;
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is MemberAccessExpressionSyntax read && read.Expression == at && !(read.Parent is InvocationExpressionSyntax) || at.Parent is ElementAccessExpressionSyntax element && element.Expression == at)
                at = (ExpressionSyntax)at.Parent;
            if (DataEvents(s).Any(e => StartsChain(e.Node, found)))
                return true;
            if (Strip(at) == found)
                return false;
            if (at.Parent is ArgumentSyntax argument)
                return DataArgumentChanged(argument) || argument.RefKindKeyword.IsKind(SyntaxKind.None) && argument.Parent.Parent is InvocationExpressionSyntax && CollectionParameterChanged(ParameterOf(argument));
            // (`bag.Find(...).gems.Find(...)`: the list looked through is the element's)
            if (at.Parent is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax inner } && FoundCall(inner) != null)
                at = inner;
            while (at.Parent is ParenthesizedExpressionSyntax || at != found && at.Parent is MemberAccessExpressionSyntax on && on.Expression == at && !(on.Parent is InvocationExpressionSyntax))
                at = (ExpressionSyntax)at.Parent;
            return at.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax } && s is LocalDeclarationStatementSyntax && model.GetTypeInfo(at).Type is ITypeSymbol named && (IsChanged(named) || IsShared(named));
        }

        // Whether what a line writes, or a method that changes what it is called on, is reached from `call`.
        static bool StartsChain(SyntaxNode written, ExpressionSyntax call)
        {
            var target = written switch
            {
                AssignmentExpressionSyntax a => a.Left,
                PrefixUnaryExpressionSyntax u => u.Operand,
                PostfixUnaryExpressionSyntax u => u.Operand,
                InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } => on.Expression,
                _ => null,
            };
            while (target != null && target != call)
                target = target switch
                {
                    MemberAccessExpressionSyntax read => read.Expression,
                    ElementAccessExpressionSyntax element => element.Expression,
                    ParenthesizedExpressionSyntax inside => inside.Expression,
                    _ => null,
                };
            return target != null;
        }

        // What a pattern asks of an object: a name for it, and tests of its fields, each written after the name.
        // False for a pattern that asks anything else.
        bool NoneAsked(PatternSyntax pattern, out SingleVariableDesignationSyntax named, out bool not, out Rewrite test)
        {
            named = null;
            not = false;
            test = new Rewrite(default(TextSpan));
            while (pattern is UnaryPatternSyntax || pattern is ParenthesizedPatternSyntax)
            {
                if (pattern is UnaryPatternSyntax negated)
                    not = !not;
                pattern = pattern is UnaryPatternSyntax of ? of.Pattern : ((ParenthesizedPatternSyntax)pattern).Pattern;
            }
            switch (pattern)
            {
                case DeclarationPatternSyntax { Designation: SingleVariableDesignationSyntax as_ } typed when IsDataClass(model.GetTypeInfo(typed.Type).Type) && Same(model.GetTypeInfo(typed.Type).Type, model.GetTypeInfo(((IsPatternExpressionSyntax)pattern.Ancestors().First(a => a is IsPatternExpressionSyntax)).Expression).Type):
                    named = as_;
                    return true;
                case RecursivePatternSyntax { PositionalPatternClause: null, Type: null } any:
                    if (any.Designation != null && !(any.Designation is SingleVariableDesignationSyntax))
                        return false;
                    named = any.Designation as SingleVariableDesignationSyntax;
                    foreach (var part in any.PropertyPatternClause?.Subpatterns ?? default)
                    {
                        if (part.Pattern.DescendantNodesAndSelf().Any(n => n is VariableDesignationSyntax))
                            return false;
                        test.Write(" && ").Write("\u0001").Write(".").Copy(part.ExpressionColon.Expression.Span).Write(" is ").Copy(part.Pattern.Span);
                    }
                    return true;
            }
            return false;
        }

        static Rewrite Tested(TextSpan at, string name, bool not, Rewrite test)
        {
            var by = new Rewrite(at);
            if (test.Pieces.Count == 0)
                return by.Write(name + (not ? " == null" : " != null"), at);
            by.Write((not ? "!(" : "(") + name + " != null", at);
            foreach (var piece in test.Pieces)
                by.Pieces.Add(piece.Text == "\u0001" ? (name, default) : piece);
            return by.Write(")");
        }

        // `it?.count + 1`, which is none where `it` is: `(it != null ? it.count + 1 : 0)` before `?? 0`
        bool NoneCounted(ConditionalAccessExpressionSyntax asked, string name, List<Rewrite> changes)
        {
            if (asked.WhenNotNull.DescendantNodesAndSelf().Any(n => n is ConditionalAccessExpressionSyntax) || asked.Expression is ParenthesizedExpressionSyntax || model.GetTypeInfo(asked.WhenNotNull).Type is var given && (given == null || IsNullable(given)))
                return false;
            bool Counts(SyntaxNode one) => one is ExpressionSyntax whole && IsNullable(model.GetTypeInfo(whole).Type);
            bool Beside(ExpressionSyntax other) => Calm(other) && !IsNullable(model.GetTypeInfo(other).Type) && !other.DescendantNodesAndSelf().Any(n => n is ConditionalAccessExpressionSyntax);
            SyntaxNode sum = null, at = asked;
            for (; ; at = at.Parent)
            {
                if (at.Parent is ParenthesizedExpressionSyntax)
                    continue;
                bool counted = at.Parent is BinaryExpressionSyntax by && by.Kind() is SyntaxKind.AddExpression or SyntaxKind.SubtractExpression or SyntaxKind.MultiplyExpression or SyntaxKind.DivideExpression or SyntaxKind.ModuloExpression && Beside(by.Left == at ? by.Right : by.Left)
                    || at.Parent is PrefixUnaryExpressionSyntax minus && minus.IsKind(SyntaxKind.UnaryMinusExpression);
                if (!counted || !Counts(at.Parent))
                    break;
                sum = at.Parent;
            }
            if (sum == null)
                return false;
            Rewrite Sum(Rewrite to) => to.Copy(TextSpan.FromBounds(sum.SpanStart, asked.SpanStart)).Write(name, asked.Span).Copy(TextSpan.FromBounds(asked.OperatorToken.Span.End, sum.Span.End));
            if (at.Parent is BinaryExpressionSyntax b && b.Left == at && !IsNull(b.Right) && model.GetTypeInfo(b.Right).Type is ITypeSymbol with && with.IsValueType && !IsNullable(with))
            {
                if (b.IsKind(SyntaxKind.CoalesceExpression))
                    changes.Add(Sum(new Rewrite(TextSpan.FromBounds(b.SpanStart, b.Right.SpanStart)).Write("(" + name + " != null ? ", asked.Span)).Write(" : "));
                else if (b.Kind() is SyntaxKind.LessThanExpression or SyntaxKind.LessThanOrEqualExpression or SyntaxKind.GreaterThanExpression or SyntaxKind.GreaterThanOrEqualExpression or SyntaxKind.EqualsExpression or SyntaxKind.NotEqualsExpression)
                    changes.Add(Sum(new Rewrite(TextSpan.FromBounds(b.SpanStart, at.Span.End)).Write("(" + name + (b.IsKind(SyntaxKind.NotEqualsExpression) ? " == null || " : " != null && "), asked.Span)));
                else
                    return false;
                changes.Add(new Rewrite(new TextSpan(b.Span.End, 0), ")"));
                return true;
            }
            if (at.Parent is BinaryExpressionSyntax)
                return false;
            changes.Add(Sum(new Rewrite(sum.Span).Write("(" + name + " != null ? ", asked.Span)).Write(" : default(" + ((INamedTypeSymbol)model.GetTypeInfo(sum).Type).ToMinimalDisplayString(model, asked.SpanStart) + "))"));
            return true;
        }

        // `it?.count` with what is made of it: `(it != null ? it.count : 0)`.
        bool NoneAsked(ConditionalAccessExpressionSyntax asked, string name, StatementSyntax s, List<Rewrite> changes)
        {
            if (asked.WhenNotNull.DescendantNodesAndSelf().Any(n => n is ConditionalAccessExpressionSyntax) || asked.Expression is ParenthesizedExpressionSyntax)
                return false;
            var read = TextSpan.FromBounds(asked.OperatorToken.Span.End, asked.Span.End);
            // `it?.Take(2);`
            if (asked.Parent is ExpressionStatementSyntax line)
            {
                changes.Add(new Rewrite(asked.Span).Write("if (" + name + " != null) " + name, asked.Expression.Span).Copy(read));
                return line != null;
            }
            SyntaxNode at = asked;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            if (at.Parent is BinaryExpressionSyntax b && b.Left == at)
            {
                if (b.IsKind(SyntaxKind.CoalesceExpression))
                {
                    // `it?.owner ?? spare`, whose owner may be none itself: `(it != null && it.owner != null ? it.owner : spare)`
                    var given = model.GetTypeInfo(asked.WhenNotNull).Type;
                    bool number = IsNullable(given);
                    if (given != null && (number ? !IsNullable(model.GetTypeInfo(b.Right).Type) : !given.IsValueType && !IsText(given) && !IsShared(given) && (!IsDataClass(given) || NoneTag(given) != null)))
                    {
                        bool calm = Calm(asked.WhenNotNull);
                        if (calm)
                            changes.Add(new Rewrite(TextSpan.FromBounds(b.SpanStart, b.Right.SpanStart)).Write("(" + name + " != null && " + name, asked.Span).Copy(read).Write(" != null ? " + name, asked.Span).Copy(read).Write((number ? ".Value" : "") + " : "));
                        else // (what does something to give it is worked out once)
                            changes.Add(new Rewrite(TextSpan.FromBounds(b.SpanStart, b.Right.SpanStart)).Write("((" + name + " != null ? " + name, asked.Span).Copy(read).Write(" : null) ?? "));
                        changes.Add(new Rewrite(new TextSpan(b.Span.End, 0), ")"));
                        return true;
                    }
                    changes.Add(new Rewrite(TextSpan.FromBounds(b.SpanStart, b.Right.SpanStart)).Write("(" + name + " != null ? " + name, asked.Span).Copy(read).Write(" : "));
                    changes.Add(new Rewrite(new TextSpan(b.Span.End, 0), ")"));
                    return true;
                }
                bool order = b.IsKind(SyntaxKind.LessThanExpression) || b.IsKind(SyntaxKind.LessThanOrEqualExpression) || b.IsKind(SyntaxKind.GreaterThanExpression) || b.IsKind(SyntaxKind.GreaterThanOrEqualExpression);
                if ((order || b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && !IsNull(b.Right) && model.GetTypeInfo(b.Right).Type is ITypeSymbol with && (with.IsValueType && with.OriginalDefinition.SpecialType != SpecialType.System_Nullable_T || b.Right is LiteralExpressionSyntax))
                {
                    changes.Add(new Rewrite(TextSpan.FromBounds(b.SpanStart, at.Span.End)).Write("(" + name + (b.IsKind(SyntaxKind.NotEqualsExpression) ? " == null || " : " != null && ") + name, asked.Span).Copy(read));
                    changes.Add(new Rewrite(new TextSpan(b.Span.End, 0), ")"));
                    return true;
                }
                return false;
            }
            // A number or none: `int? n = it?.count;`
            if (model.GetTypeInfo(asked).Type is INamedTypeSymbol { OriginalDefinition: { SpecialType: SpecialType.System_Nullable_T } } maybe)
            {
                changes.Add(new Rewrite(asked.Span).Write("(" + name + " != null ? " + name, asked.Span).Copy(read).Write(" : default(" + maybe.ToMinimalDisplayString(model, asked.SpanStart) + "))"));
                return true;
            }
            return false;
        }

        // `e` kept in a local before the statement, and the local in its place, or the test it is asked. Where the
        // statement only comes to it after a condition, the `if` is made two.
        bool Kept(ExpressionSyntax e, StatementSyntax s, string named, List<Rewrite> changes, IsPatternExpressionSyntax asked = null, bool not = false, Rewrite test = null, string type = "var")
        {
            // `while (items.Find(...) is { } it) ...`: asked each time round
            if (s is WhileStatementSyntax round && round.Condition.Span.Contains(e.Span) && asked != null && Strip(round.Condition) == asked)
            {
                var ask = Tested(asked.Span, named ??= FoundName(s, "found"), not, test);
                changes.Add(new Rewrite(round.Condition.Span, "true"));
                var begins = new Rewrite(new TextSpan(round.Statement.SpanStart, 0)).Write("{ var " + named + " = ", e.Span).Copy(e.Span).Write("; if (!(");
                begins.Pieces.AddRange(ask.Pieces);
                changes.Add(begins.Write(")) break; "));
                changes.Add(new Rewrite(new TextSpan(round.Statement.Span.End, 0), " }"));
                return true;
            }
            if (!(s is ExpressionStatementSyntax || s is LocalDeclarationStatementSyntax || s is ReturnStatementSyntax || s is IfStatementSyntax || s is SwitchStatementSyntax))
                return false;
            var whole = asked ?? e;
            string name = named ?? FoundName(s, "found");
            // What runs before it in the statement
            var before = s.DescendantNodes(n => !(n is StatementSyntax) || n == s).Where(n => n.Span.End <= e.SpanStart).ToList();
            bool sure = Always(whole, s);
            bool moved = before.Any(n => n is AssignmentExpressionSyntax || n is PostfixUnaryExpressionSyntax || n is PrefixUnaryExpressionSyntax u && (u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression)) || n is InvocationExpressionSyntax run && !ChangesNothing(run));
            var replaced = asked == null ? new Rewrite(e.Span).Write(name, e.Span) : Tested(asked.Span, name, not, test);
            string keeps = type + " " + name + " = ";
            if (!moved && (sure || ChangesNothing(e) && !(s is IfStatementSyntax { Else: null })))
            {
                bool line = s.Parent is BlockSyntax || s.Parent is SwitchSectionSyntax;
                if (!line && (s is LocalDeclarationStatementSyntax || s.Parent is LabeledStatementSyntax))
                    return false;
                changes.Add(new Rewrite(new TextSpan(s.SpanStart, 0)).Write((line ? "" : "{ ") + keeps, e.Span).Copy(e.Span).Write("; "));
                changes.Add(replaced);
                if (!line)
                    changes.Add(new Rewrite(new TextSpan(s.Span.End, 0), " }"));
                return true;
            }
            // `if (turn > 2 && items.Find(...) is { } it) ...`: the `&&` it is right of, and those around it
            if (!(s is IfStatementSyntax { Else: null } branch))
                return false;
            BinaryExpressionSyntax and = null;
            foreach (var a in whole.Ancestors().TakeWhile(a => a != s))
                if (a is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.LogicalAndExpression } both && both.Right.Span.Contains(whole.Span))
                {
                    and = both;
                    break;
                }
            if (and == null || and.Ancestors().TakeWhile(a => a != s).Any(a => !(a is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.LogicalAndExpression } up && up.Left == a.ChildNodes().First()))
                || whole.Ancestors().TakeWhile(a => a != and).Any(a => a is ConditionalExpressionSyntax || a is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.LogicalOrExpression })
                || before.Any(n => n.SpanStart >= and.OperatorToken.SpanStart && (n is InvocationExpressionSyntax || n is AssignmentExpressionSyntax)))
                return false;
            // (A name the lines after the `if` read is one they can't here)
            if (asked != null && s.Parent.Under<IdentifierNameSyntax>().Any(use => use.SpanStart > s.Span.End && use.Identifier.ValueText == name && model.GetSymbolInfo(use).Symbol is ILocalSymbol leaked && s.Span.Contains(leaked.Locations[0].SourceSpan)))
                return false;
            changes.Add(new Rewrite(and.OperatorToken.Span).Write(") { " + keeps, e.Span).Copy(e.Span).Write("; if ("));
            changes.Add(replaced);
            changes.Add(new Rewrite(new TextSpan(s.Span.End, 0), " }"));
            return true;
        }

        // Whether an expression only works a value out: run early, nothing can tell.
        bool ChangesNothing(ExpressionSyntax e) => e.DescendantNodesAndSelf().All(n => n switch
        {
            AssignmentExpressionSyntax _ or PostfixUnaryExpressionSyntax _ or AwaitExpressionSyntax _ => false,
            PrefixUnaryExpressionSyntax u => !u.IsKind(SyntaxKind.PreIncrementExpression) && !u.IsKind(SyntaxKind.PreDecrementExpression),
            InvocationExpressionSyntax call => model.GetSymbolInfo(call).Symbol is IMethodSymbol method && ((method.ReducedFrom ?? method).DeclaringSyntaxReferences.Length > 0
                ? RunsOf(method) is DataEvent runs && runs.Whole.Count == 0 && runs.Grown.Count == 0 && runs.Of.Count == 0 : QuietLibrary(method) || IsLinq(method) || method.Name is "Find" or "FindLast" or "FindIndex" or "Exists"),
            _ => true,
        });
    }
}
