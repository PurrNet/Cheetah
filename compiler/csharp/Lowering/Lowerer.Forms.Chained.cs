using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    // `a = b = 0;`, `rb.linearVelocity = rb.angularVelocity = Vector3.zero;`, `int a = b = 0;`: Purr's assignment is a
    // statement, so each is one of its own, the last first as C# gives them their values.
    public sealed partial class Lowerer
    {
        // An assignment written on a line before: what is read where its value is taken
        readonly Dictionary<ExpressionSyntax, ExpressionSyntax> chainRead = new Dictionary<ExpressionSyntax, ExpressionSyntax>();
        // A chain's value kept in a local first, for the places that don't read back what they are given
        readonly Dictionary<ExpressionSyntax, string> chainKept = new Dictionary<ExpressionSyntax, string>();
        // The local with what the place of a `+=` held before the line ran what changes it
        readonly Dictionary<ExpressionSyntax, string> chainWas = new Dictionary<ExpressionSyntax, string>();
        // ...which is only read as that is kept
        ExpressionSyntax chainReads;

        // The assignment whose value `e` is given, where the two are lines of their own
        static AssignmentExpressionSyntax ChainedIn(ExpressionSyntax e) =>
            e is AssignmentExpressionSyntax a && !a.IsKind(SyntaxKind.CoalesceAssignmentExpression) ? AssignmentIn(a.Right) : null;

        static AssignmentExpressionSyntax AssignmentIn(ExpressionSyntax value)
        {
            while (value is ParenthesizedExpressionSyntax p)
                value = p.Expression;
            return value is AssignmentExpressionSyntax inner && !inner.IsKind(SyntaxKind.CoalesceAssignmentExpression)
                && !(inner.Left is TupleExpressionSyntax) && !(inner.Left is DeclarationExpressionSyntax) ? inner : null;
        }

        bool ChainedStatement(ExpressionSyntax e, int depth)
        {
            var inner = ChainedIn(e);
            if (inner == null || chainRead.ContainsKey(inner))
                return false;
            // C# finds each place before it assigns any: a place found through one assigned after it in the line
            var outer = (AssignmentExpressionSyntax)e;
            bool adds = !outer.IsKind(SyntaxKind.SimpleAssignmentExpression), calm = true;
            for (var assigned = inner; assigned != null; assigned = ChainedIn(assigned))
            {
                calm &= Calm(assigned.Left) && (ChainedIn(assigned) != null || Calm(assigned.Right));
                if (adds && MayBeOne(outer.Left, assigned.Left))
                {
                    RefuseAt(outer.Left, "PCS0133", $"This line changes `{outer.Left}`, and also assigns `{assigned.Left}`. Assign them one at a time.");
                    return true;
                }
                if (PlaceRoot(assigned.Left) is ISymbol root && IsWholePlace(assigned.Left) && FoundThrough(outer.Left, root))
                {
                    RefuseAt(outer.Left, "PCS0133", $"`{outer.Left}` depends on `{assigned.Left}`, which this line also assigns. Assign them one at a time.");
                    return true;
                }
            }
            var indexes = ChainIndexes(outer, depth); // (the places')
            // C# reads what `+=` adds to before it works out the value, which may change it
            bool back = ReadsBack(outer.Left);
            string was = adds && !calm && (back || ChangedBy(outer.Right, outer.Left)) ? FormLocal(outer.Left, (LastName(outer.Left) ?? "value") + "Was") : null;
            if (was != null)
            {
                chainReads = outer.Left;
                LineOf(depth, outer.Left, () => "var " + was + " = " + Expression(outer.Left) + ";");
                chainReads = null;
            }
            var kept = ChainWritten(inner, depth);
            if (was != null && back)
                Line(depth, Expression(outer.Left) + " = " + was + ";");
            else if (was != null)
                chainWas[outer] = was; // (another entity's is written in its Edit)
            ExpressionStatement(e, depth);
            // (a property of the game's or the engine's, which its own code sets)
            if (chainWas.Remove(outer))
                RefuseAt(outer.Left, "PCS0133", $"`{outer.Right}` may change `{outer.Left}`, which this line adds to. Assign them one at a time.");
            ChainDone(inner, kept);
            foreach (var index in indexes)
                chainKept.Remove(index);
            return true;
        }

        // A property the game wrote the `set` of
        bool IsSetByCode(ExpressionSyntax place) =>
            model.GetSymbolInfo(Strip(place)).Symbol is IPropertySymbol { DeclaringSyntaxReferences: { Length: > 0 } } property && !IsAutoProperty(property);

        // Whether what `value` runs may change `place`, on this object or another. The game's own methods are looked into
        bool ChangedBy(ExpressionSyntax value, ExpressionSyntax place) =>
            IsSetByCode(place) ? !DoesNothing(value)
                : FieldAt(place) is ISymbol field && MayWrite(value, field, new HashSet<ISymbol>(SymbolEqualityComparer.Default));

        // The field, whoever's it is, that a place is in: `hp` of `Pick().hp`, `at` of `mate.at.x`, `marks` of `marks[0]`
        ISymbol FieldAt(ExpressionSyntax place)
        {
            for (var e = Strip(place); ;)
            {
                if (e is ElementAccessExpressionSyntax el)
                    e = Strip(el.Expression);
                else if (e is MemberAccessExpressionSyntax m && model.GetTypeInfo(m.Expression).Type is { IsValueType: true })
                    e = Strip(m.Expression);
                else
                    return model.GetSymbolInfo(e).Symbol;
            }
        }

        bool MayWrite(SyntaxNode code, ISymbol field, HashSet<ISymbol> seen)
        {
            if (Writes(code.DescendantNodesAndSelf().ToList()).Any(written => Same(FieldAt(written), field)))
                return true;
            foreach (var node in code.DescendantNodesAndSelf())
            {
                var symbol = node is InvocationExpressionSyntax || node is BaseObjectCreationExpressionSyntax || node is IdentifierNameSyntax ? model.GetSymbolInfo(node).Symbol : null;
                if (node is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call && !OnlyAsks(call) && Same(FieldAt(on.Expression), field))
                    return true; // (`marks.Clear()`)
                if (symbol is IPropertySymbol property ? IsAutoProperty(property) : !(symbol is IMethodSymbol) || node is IdentifierNameSyntax)
                    continue;
                symbol = ((symbol as IMethodSymbol)?.ReducedFrom ?? symbol).OriginalDefinition;
                if (symbol is IMethodSymbol { MethodKind: MethodKind.DelegateInvoke })
                    return true;
                if (symbol.DeclaringSyntaxReferences.Length == 0 || !seen.Add(symbol))
                    continue;
                if (symbol.IsAbstract || symbol.IsVirtual || symbol.IsOverride)
                    return true;
                var was = model;
                bool writes = false;
                foreach (var declared in symbol.DeclaringSyntaxReferences)
                {
                    var body = declared.GetSyntax();
                    model = ModelOf(body);
                    writes |= MayWrite(body, field, seen);
                }
                model = was;
                if (writes)
                    return true;
            }
            return false;
        }

        // Whether two places are one, or may be: the same name, or elements of one list whose indexes aren't two constants
        bool MayBeOne(ExpressionSyntax a, ExpressionSyntax b)
        {
            (a, b) = (Strip(a), Strip(b));
            if (a is ElementAccessExpressionSyntax one && b is ElementAccessExpressionSyntax other)
                return SyntaxFactory.AreEquivalent(Strip(one.Expression), Strip(other.Expression)) && !one.ArgumentList.Arguments.Zip(other.ArgumentList.Arguments, (x, y) =>
                    model.GetConstantValue(x.Expression) is { HasValue: true } first && model.GetConstantValue(y.Expression) is { HasValue: true } second && !Equals(first.Value, second.Value)).Any(apart => apart);
            return IsWholePlace(a) && IsWholePlace(b) ? Same(PlaceRoot(a), PlaceRoot(b)) : SyntaxFactory.AreEquivalent(a, b);
        }

        // `lanes[Next()] = last = Next();`: C# works out where each value goes from the left, before the value. The places
        // are written after it, so what finds them is kept in locals first, where anything could change it.
        List<ExpressionSyntax> ChainIndexes(AssignmentExpressionSyntax outer, int depth)
        {
            var chain = new List<AssignmentExpressionSyntax>();
            for (var a = outer; a != null; a = ChainedIn(a))
                chain.Add(a);
            return IndexesFirst(chain.Select(a => a.Left), chain[chain.Count - 1].Right, depth);
        }

        // What finds `places`, kept in locals before the line, where anything the line does could change it
        List<ExpressionSyntax> IndexesFirst(IEnumerable<ExpressionSyntax> places, ExpressionSyntax value, int depth)
        {
            var kept = new List<ExpressionSyntax>();
            // (`Pick().hp = last = Next();`: whose it is, where finding that does something, then what each `[]` is given)
            var found = places.Select(place => (Place: place, From: FoundFrom(place) is var from && !(from is ElementAccessExpressionSyntax) && !Calm(from) ? from : null, At: PlaceIndexes(place).ToList())).ToList();
            var run = found.SelectMany(place => place.At.Append(place.From)).Append(value).Where(e => e != null && !Calm(e)).SelectMany(e => e.DescendantNodesAndSelf()).ToList();
            // What the line changes: its places, and what the code it runs writes
            var changed = new HashSet<ISymbol>(places.Concat(Writes(run)).Select(PlaceRoot).Where(s => s != null), SymbolEqualityComparer.Default);
            bool within = run.OfType<InvocationExpressionSyntax>().Any(call => model.GetSymbolInfo(call).Symbol is IMethodSymbol { MethodKind: MethodKind.LocalFunction });
            // Whether a name still says what it did once the places before it are written
            bool Stays(SimpleNameSyntax name) => StaysBut(name, changed);
            bool StaysBut(SimpleNameSyntax name, HashSet<ISymbol> set) => model.GetSymbolInfo(name).Symbol is var symbol && !set.Contains(symbol) && symbol switch
            {
                ITypeSymbol or IMethodSymbol { Name: "GetComponent", DeclaringSyntaxReferences: { Length: 0 } } => true,
                IFieldSymbol { IsConst: true } => true,
                ILocalSymbol { RefKind: RefKind.None } or IParameterSymbol { RefKind: RefKind.None } => !within,
                ILocalSymbol or IParameterSymbol => false, // (a `ref`, which may be one of the places)
                IPropertySymbol or IMethodSymbol when symbol.DeclaringSyntaxReferences.Length > 0 => false, // (the game's own code may read one)
                _ => run.Count == 0,
            };
            // (`next.hp = last.hp = 0;` sets neither `next` nor `last`)
            var set = new HashSet<ISymbol>(places.Concat(Writes(run)).Select(place => OtherOf(place)?.Parent is MemberAccessExpressionSyntax its ? model.GetSymbolInfo(its).Symbol : PlaceRoot(place)).Where(s => s != null), SymbolEqualityComparer.Default);
            var written = new HashSet<ISymbol>(places.Concat(Writes(run)).Select(FieldAt).Where(s => s != null), SymbolEqualityComparer.Default);
            void Keep(ExpressionSyntax e, string named, System.Func<string> text)
            {
                string name = FormLocal(e, named);
                LineOf(depth, e, () => NamedAs(e) + name + " = " + text() + ";");
                chainKept[e] = name;
                kept.Add(e);
            }
            foreach (var place in found)
            {
                // (`target.hp = last = Next();`: also where Next() may make `target` another)
                var whose = OtherOf(place.Place) is ExpressionSyntax other && !chainKept.ContainsKey(other) && !other.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().All(name => StaysBut(name, set)) ? other : place.From;
                // (`gem = row.spare = (row = row2).gem;`: and the object or the list, where the line may put another there)
                if (SayCopies && ObjectAt(place.Place) is ExpressionSyntax its && !chainKept.ContainsKey(its) && (IsGiven(its) || !its.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().All(name => StaysBut(name, written))))
                    whose = its;
                if (whose != null && !chainKept.ContainsKey(whose))
                    Keep(whose, whose is InvocationExpressionSyntax || IsPlace(whose) ? "whose" : "purrWhose", () => Expression(whose)); // (as WhoseFirst names it)
                foreach (var index in place.At)
                {
                    bool end = Strip(index).IsKind(SyntaxKind.IndexExpression);
                    if (chainKept.ContainsKey(index) || index.Ancestors().Any(kept.Contains) || model.GetConstantValue(index).HasValue
                        || Calm(index) && !(end && run.Count > 0) && index.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().All(Stays))
                        continue;
                    Keep(index, "at", () => end ? FromEnd(index.FirstAncestorOrSelf<ElementAccessExpressionSyntax>()) : Expression(index));
                }
            }
            return kept;
        }

        // A line made of `of`, after what working it out has to have on lines before
        void LineOf(int depth, ExpressionSyntax of, System.Func<string> write)
        {
            var before = new List<string>();
            string line = WithAhead(of, before, write);
            foreach (var read in before)
                Line(depth, read);
            Line(depth, line);
        }

        // `int a = b = 0;`
        bool ChainedDeclaration(LocalDeclarationStatementSyntax d, int depth)
        {
            if (d.Declaration.Variables.Count != 1 || !(d.Declaration.Variables[0].Initializer?.Value is ExpressionSyntax value)
                || !(AssignmentIn(value) is AssignmentExpressionSyntax inner) || chainRead.ContainsKey(inner))
                return false;
            var indexes = ChainIndexes(inner, depth);
            var kept = ChainWritten(inner, depth);
            Statement(d, depth);
            ChainDone(inner, kept);
            foreach (var index in indexes)
                chainKept.Remove(index);
            return true;
        }

        // Works out the values in `given` in the order they're written, each in a local, where what they're for is written in
        // another: only where there are several and one of them does something. OrderDone, once it's written
        List<ExpressionSyntax> InOrder(IEnumerable<ExpressionSyntax> given, int depth)
        {
            var kept = new List<ExpressionSyntax>();
            var values = given.SelectMany(ValuesIn).ToList();
            if (values.Count < 2 && !values.Any(value => model.GetTypeInfo(value).Type?.IsReferenceType == true) || values.All(Calm))
                return kept;
            foreach (var value in values.Where(value => !IsSteady(value)))
            {
                string name = FormLocal(value, "given");
                var type = model.GetTypeInfo(value).Type;
                bool bits = type.SpecialType == SpecialType.System_UInt32; // (Godot's layers)
                LineOf(depth, value, () => (bits ? "long" : type.IsReferenceType || type.Name == "Basis" ? "var" : TypeName(type, value)) + " " + name + " = " + (bits ? GodotQueryMask(value) : Expression(value)) + ";");
                chainKept[value] = name;
                kept.Add(value);
            }
            return kept;
        }

        void OrderDone(List<ExpressionSyntax> kept)
        {
            foreach (var value in kept)
                chainKept.Remove(value);
        }

        // The numbers and vectors `e` is made of, as written: itself, where it is one
        IEnumerable<ExpressionSyntax> ValuesIn(SyntaxNode e)
        {
            if (e is AssignmentExpressionSyntax set && SetsMember(set))
                return ValuesIn(set.Right);
            if (e is ExpressionSyntax value && model.GetTypeInfo(value).Type is ITypeSymbol { IsValueType: true } type
                && (type.SpecialType != SpecialType.None || GodotValueTypes.ContainsKey(type.Name) && IsGodot(type as INamedTypeSymbol) && !IsGodotTransform(type) && type.Name != "Basis"))
                return new[] { value };
            // (a node or a basis the game's own code gives, of which several things are read)
            if (e is InvocationExpressionSyntax call && !DoesNothing(call) && model.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } } made
                && (made.ReturnType.IsReferenceType || made.ReturnType.Name == "Basis"))
                return new[] { (ExpressionSyntax)e };
            return e is TypeSyntax && !(e is NameSyntax) ? Enumerable.Empty<ExpressionSyntax>() : e.ChildNodes().SelectMany(ValuesIn);
        }

        void ChainDone(AssignmentExpressionSyntax inner, ExpressionSyntax kept)
        {
            chainRead.Remove(inner);
            if (kept != null)
                chainKept.Remove(kept);
        }

        // Writes the lines of the assignment `inner`, and what its value is read as after them. Gives the value it
        // kept in a local, if it kept one.
        ExpressionSyntax ChainWritten(AssignmentExpressionSyntax inner, int depth)
        {
            var last = inner;
            while (ChainedIn(last) is AssignmentExpressionSyntax next)
                last = next;
            bool readBack = !inner.IsKind(SyntaxKind.SimpleAssignmentExpression) || ReadsBack(inner.Left);
            // A property's value isn't read back (its `set` may keep another): the value itself, worked out once
            if (!readBack && !chainKept.ContainsKey(last.Right) && !IsSteady(last.Right))
            {
                string kept = FormLocal(last.Right, (LastName(last.Left) ?? "value") + "Next");
                var type = model.GetTypeInfo(last).Type;
                LineOf(depth, last.Right, () => (type != null && (type.IsValueType || SayCopies && SaysNoType(last.Right)) ? TypeName(type, last) : "var") + " " + kept + " = " + Expression(last.Right) + ";");
                chainKept[last.Right] = kept;
                ExpressionStatement(inner, depth);
                chainRead[inner] = last.Right;
                return last.Right;
            }
            ExpressionStatement(inner, depth);
            chainRead[inner] = readBack ? inner.Left : last.Right;
            return null;
        }

        // What is written for `e` where a line before has worked it out
        string ChainValue(ExpressionSyntax e)
        {
            if (chainKept.Count > 0 && chainKept.TryGetValue(e, out var kept))
                return kept;
            return chainRead.Count > 0 && chainRead.TryGetValue(e, out var read) ? Expression(read) : null;
        }

        // The value a chain's place is given, where the code looks at what is written: `"Dead"` of `tag = other.tag = "Dead";`
        static ExpressionSyntax ChainEnd(ExpressionSyntax value) =>
            AssignmentIn(value) is AssignmentExpressionSyntax inner && inner.IsKind(SyntaxKind.SimpleAssignmentExpression) ? ChainEnd(inner.Right) : value;

        // Whether a place gives back exactly what it was given: a local, a parameter, a field, an element. Another
        // entity's is written through the World, which may have no such entity.
        bool ReadsBack(ExpressionSyntax place)
        {
            if (!Calm(place) || ThroughIdentity(place))
                return false;
            place = Strip(place);
            return place is ElementAccessExpressionSyntax || model.GetSymbolInfo(place).Symbol is ISymbol s && (s is ILocalSymbol || s is IParameterSymbol || s is IFieldSymbol);
        }

        // A value nothing a line assigns can change: a constant, `Vector3.zero`, `-1f`
        bool IsSteady(ExpressionSyntax e)
        {
            e = Strip(e);
            if (e is LiteralExpressionSyntax || model.GetConstantValue(e).HasValue)
                return true;
            return e is MemberAccessExpressionSyntax m && model.GetSymbolInfo(m).Symbol is IPropertySymbol p && p.IsStatic && p.IsReadOnly
                && (IsUnity(p.ContainingType) || IsGodot(p.ContainingType) || IsMathematics(p.ContainingType)) && p.ContainingType.IsValueType;
        }

        bool FoundThrough(ExpressionSyntax place, ISymbol root)
        {
            var one = new HashSet<ISymbol>(SymbolEqualityComparer.Default) { root };
            return PlaceIndexes(place).Any(index => Mentions(index, one))
                || !IsWholePlace(place) && Same(PlaceRoot(place), root) && model.GetTypeInfo(FoundFrom(place)).Type?.IsReferenceType == true;
        }

        // The simulated object whose member a place is, where that isn't the code's own: `target.next` of `target.next.at.x`
        ExpressionSyntax OtherOf(ExpressionSyntax place)
        {
            for (var e = Strip(place); e != null && !(e is ThisExpressionSyntax);)
            {
                e = e is MemberAccessExpressionSyntax m ? Strip(m.Expression) : e is ElementAccessExpressionSyntax el ? Strip(el.Expression) : null;
                if (e != null && !(e is ThisExpressionSyntax) && IsIdentity(model.GetTypeInfo(e).Type))
                    return e;
            }
            return null;
        }

        // The object of the game's, or the list, that a place is in: `row.gem` of `row.gem.at.x`, `lists[0]` of `lists[0][1]`
        ExpressionSyntax ObjectAt(ExpressionSyntax place)
        {
            for (var e = Strip(place); e != null;)
            {
                e = e is MemberAccessExpressionSyntax m ? Strip(m.Expression) : e is ElementAccessExpressionSyntax el ? Strip(el.Expression) : null;
                if (e is ThisExpressionSyntax)
                    return null;
                if (e != null && model.GetTypeInfo(e).Type is ITypeSymbol type && (IsDataClass(type) || IsShared(type)))
                    return e;
            }
            return null;
        }

        static ExpressionSyntax FoundFrom(ExpressionSyntax place)
        {
            for (var e = Strip(place); ;)
            {
                if (e is MemberAccessExpressionSyntax m && !(m.Expression is ThisExpressionSyntax))
                    e = Strip(m.Expression);
                else if (e is ElementAccessExpressionSyntax el)
                    e = Strip(el.Expression);
                else
                    return e;
            }
        }

        // Whether an assignment is one of a chain's, which is written as a line of its own: `b = 0` of `a = b = 0;`
        bool IsChainLine(AssignmentExpressionSyntax a)
        {
            if (a.IsKind(SyntaxKind.CoalesceAssignmentExpression) || a.Left is TupleExpressionSyntax || a.Left is DeclarationExpressionSyntax)
                return false;
            var at = Unwrapped(a);
            if (at.Parent is AssignmentExpressionSyntax outer)
                return outer.Right == at && ChainedIn(outer) == a && !SetsMember(outer) && (IsChainLine(outer) || !IsAssignmentValue(outer));
            return at.Parent is EqualsValueClauseSyntax given && given.Parent is VariableDeclaratorSyntax one && one.Parent is VariableDeclarationSyntax declared
                && declared.Variables.Count == 1 && declared.Parent is LocalDeclarationStatementSyntax;
        }

        static SyntaxNode Unwrapped(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax p)
                at = p;
            return at;
        }

        // `new Row { score = s }`, `row with { score = s }`: a member of what is made. In `new[] { a = 1 }` and in a map's
        // `{ 1, a = 2 }` an assignment is one of the values, as anywhere else
        static bool SetsMember(SyntaxNode set) => set is AssignmentExpressionSyntax && set.Parent is InitializerExpressionSyntax made
            && (made.IsKind(SyntaxKind.ObjectInitializerExpression) || made.IsKind(SyntaxKind.WithInitializerExpression));

        // An assignment whose value something takes in the middle of a line: `while ((n = Next()) > 0)`, `F(x = 3)`. That's
        // anywhere but where it is a line of its own, or gives a new object its members
        bool IsAssignmentValue(AssignmentExpressionSyntax a)
        {
            if (IsChainLine(a))
                return false;
            var at = Unwrapped(a);
            return at.Parent switch
            {
                InitializerExpressionSyntax _ => at != a || !SetsMember(a),
                // (A chain's lambda, in its loop: Lowerer.Linq.cs)
                AnonymousFunctionExpressionSyntax lambda => lambda.Parent is ArgumentSyntax && ModelOf(lambda).GetSymbolInfo(lambda).Symbol is IMethodSymbol { ReturnsVoid: false },
                ExpressionStatementSyntax _ => false,
                ForStatementSyntax f => f.Condition == at,
                ArrowExpressionClauseSyntax arrow => arrow.Parent switch
                {
                    MethodDeclarationSyntax m => !(m.ReturnType is PredefinedTypeSyntax gives && gives.Keyword.IsKind(SyntaxKind.VoidKeyword)),
                    LocalFunctionStatementSyntax f => !(f.ReturnType is PredefinedTypeSyntax gives && gives.Keyword.IsKind(SyntaxKind.VoidKeyword)),
                    AccessorDeclarationSyntax x => x.IsKind(SyntaxKind.GetAccessorDeclaration),
                    ConstructorDeclarationSyntax _ => false,
                    _ => true,
                },
                _ => true,
            };
        }

        // `Func<int> next = () => count += 1;`: what the lambda gives. (An Action's is a line of its own)
        bool IsLambdaValue(AssignmentExpressionSyntax a) =>
            Unwrapped(a).Parent is AnonymousFunctionExpressionSyntax lambda && model.GetSymbolInfo(lambda).Symbol is IMethodSymbol { ReturnsVoid: false } gives && !(IsTask(gives.ReturnType, out var result) && result == null);

        static string AssignmentValueRefused(AssignmentExpressionSyntax a) =>
            $"`{a}` can't be used as a value in the middle of a line in simulated code. Write `{a};` on its own line first, then use `{a.Left}`.";
    }
}
