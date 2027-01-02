// What the simulation's code shares. C# says when an object is
// copied (`new List<int>(a)`, `a.ToArray()`), and the Purr written for it says nothing, as the simulation's values are
// copied wherever they are put. `purr-cs --say-copies` writes them as `a.Copy()`, and says the names of the types that are
// plain values in C# too: its structs and its tuples. A local is then written as it is in C#, `mut var slot = bag.slots[i];`,
// where the Purr of today has `bag.slots[i]` wherever `slot` is read, and a parameter given another object is a local of its own.

#nullable disable
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // (An analyzer built with `-p:DefineConstants=SAY_COPIES` says them as Unity compiles)
#if SAY_COPIES
        public static bool SharesObjects = true;
#else
        public static bool SharesObjects;
#endif
        // ...in this game. A world split between servers has copies of what its entities have on each of them, and nothing says which
        // server an object is of: its values are its entities' own, as they were
        readonly bool SayCopies;
        static bool HasObjects(Compilation compilation) => HasObjects(compilation.Assembly);
        static bool HasObjects(IAssemblySymbol game) => SharesObjects && !Shards(game);

        // Whether two names of one of `type` are two of one object in the Purr. A StringBuilder is text there, so whose each name is
        // is worked out here, as in today's form
        bool SaysNames(ITypeSymbol type) => SayCopies && !IsBuilder(type);

        // The structs of this game that are values in C# too, by the whole names Purr has for them
        readonly HashSet<string> plainValues = new HashSet<string>(System.StringComparer.Ordinal);

        // ...and those of its helpers (Use) that stand for a struct of Unity's. The others stand for a class (UnityCollision,
        // UnityAnimationCurve, Queue). One is named only in a game that has it: another's class of that name is an object
        static readonly string[] unityStructs =
        {
            "UnityRay", "UnityRaycastHit", "UnityRaycastHit2D", "UnityContactPoint", "UnityContactPoint2D", "UnityContactFilter2D",
            "UnityJointLimits", "UnityJointMotor", "UnityJointSpring", "UnitySoftJointLimit", "UnitySoftJointLimitSpring", "UnityJointDrive",
            "UnityJointAngleLimits2D", "UnityJointMotor2D", "UnityJointSuspension2D", "UnityJointTranslationLimits2D", "UnityKeyframe", "UnityWheelHit",
        };

        // `new List<int>(a)`, whose copy is what Purr has of `a` wherever it's put
        string Copied(string place) => SayCopies ? (IsOne(place) ? place : "(" + place + ")") + ".Copy()" : place;

        // ...and one of a list made there, `new List<int>(new int[3])`, is that list
        string CopiedOf(ExpressionSyntax e) =>
            Strip(e) is ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax or BaseObjectCreationExpressionSyntax ? Expression(e) : Copied(SayCopies && SaysNoType(e) ? OfItsType(Expression(e), model.GetTypeInfo(e).Type, e) : Expression(e));

        // Whether what's written after Purr is of all of it: `open ? rows : others` isn't one, `(open ? rows : others)[0]` is
        static bool IsOne(string purr)
        {
            int depth = 0;
            if (!purr.StartsWith("purr_value", System.StringComparison.Ordinal))
                foreach (char c in purr)
                    if (c == ' ' && depth == 0)
                        return false;
                    else
                        depth += c is '(' or '[' or '{' ? 1 : c is ')' or ']' or '}' ? -1 : 0;
            return true;
        }

        // ...of `from`, whose type can be a helper's struct with its list inside: that list is copied, as the struct's own copy
        // has the same one
        string Copied(ExpressionSyntax from)
        {
            var type = model.GetTypeInfo(from).Type;
            string place = Expression(from);
            string[] beside = RankOf(type) == 2 ? new[] { "length0", "length1" } : RankOf(type) == 3 ? new[] { "length0", "length1", "length2" } : IsQueue(type) ? new[] { "head" } : IsStack(type) ? new string[0] : null;
            if (!SayCopies || beside == null)
                return Copied(place);
            string name = TypeName(type, from);
            string made(string of) => name + " { items = " + of + ".items.Copy()" + string.Concat(beside.Select(each => ", " + each + " = " + of + "." + each)) + " }";
            if (IsPlace(Strip(from)) && Calm(Strip(from)))
                return made(place);
            string generic = name.Substring(0, name.IndexOf('<')); // (What a call gave is asked for once)
            name = generic + "<T>";
            return Use(generic + "Copy", name + " " + generic + "Copy<T>(" + name + " from) { return " + made("from") + "; }\n") + "(" + place + ")";
        }

        // `curve.keys`, `collision.contacts`: Unity gives a new array each time. One only looked in needs none
        string CopiedWhereKept(string place, ExpressionSyntax read)
        {
            SyntaxNode at = read;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent is MemberAccessExpressionSyntax || at.Parent is ElementAccessExpressionSyntax || at.Parent is ForEachStatementSyntax ? place : Copied(place);
        }

        // `name` is a value in C# too: a struct, a tuple
        void PlainValue(string name) => plainValues.Add(name);

        // A loop that changes its elements goes by number, as Purr's `foreach` gives them to read, and each has its name in it.
        // False for any other loop
        bool NamedLoop(ForEachStatementSyntax loop, int depth)
        {
            if (!(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !SaysNames(each.Type) || !mutableLocals.Contains(each) || !IsShared(each.Type) && !IsDataClass(each.Type))
                return false;
            var source = Strip(loop.Expression);
            if (!IsPlace(source) && !dataTaken.ContainsKey(source) || !IsCollection(model.GetTypeInfo(source).Type, "List") && !IsArray(source))
                return false;
            NamedLoop(loop, each, Listed(source), FreshName(loop, each.Name + "At"), new List<LambdaExpressionSyntax>(), depth);
            return true;
        }

        void NamedLoop(ForEachStatementSyntax loop, ILocalSymbol each, string list, string number, List<LambdaExpressionSyntax> tests, int depth)
        {
            Line(depth, "for (int " + number + " = 0; " + number + " < " + list + ".count; " + number + "++)");
            Line(depth, "{");
            foreach (var test in tests)
                Line(depth + 1, "if (" + Not(AskedOf(test, list + "[" + number + "]", depth + 1, Condition)) + ") continue;");
            Line(depth + 1, "mut var " + each.Name + " = " + list + "[" + number + "];");
            if (loop.Statement is BlockSyntax block)
                Statements(block.Statements, depth + 1);
            else
                Statement(loop.Statement, depth + 1);
            Line(depth, "}");
        }

        // A loop over a list or an array no place names (`Rows()`, `open ? rows : others`), or whose place the body may put
        // another in: .NET goes on over the one it began with, which has a name here. False for any other loop
        bool LoopHeld(ForEachStatementSyntax loop, ExpressionSyntax source, int depth)
        {
            var type = model.GetTypeInfo(source).Type;
            if (dataTaken.ContainsKey(source) || !IsCollection(type, "List") && !IsArray(source) || FoundSource(source, model, out _, out _) != null)
                return false;
            if (IsPlace(source) && Calm(source) && !IsGiven(source) ? !LoopMoves(loop, source) : !(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !mutableLocals.Contains(each) && !HoldsChanged(each.Type))
                return false;
            string name = LoopLocal(loop);
            for (int n = 2; dataTaken.ContainsValue(name); n++)
                name = LoopLocal(loop) + n;
            Line(depth, "{");
            Line(depth + 1, "mut " + (SaysNoType(source) && !GivesFixed(source) ? TypeName(type, source) : "var") + " " + name + " = " + Expression(source) + ";");
            dataTaken[source] = name;
            Statement(loop, depth + 1);
            dataTaken.Remove(source);
            Line(depth, "}");
            return true;
        }

        bool LoopMoves(ForEachStatementSyntax loop, ExpressionSyntax source)
        {
            if (GivenOther(loop, source) != null)
                return true;
            var holders = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var counts = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            ArgumentSyntax worked = null;
            PlaceSymbols(source, holders, counts, ref worked);
            bool reachable = counts.Any(s => IsKeptOutside(s) && dataSet.Contains(s));
            return worked != null || counts.Count > 0 && DataEvents(loop.Statement).Any(e => LoopEnds(e.Node, loop) == null && (KnownOf(e) is not DataEvent known ? reachable : known.Whole.Any(counts.Contains)));
        }

        // Whether a loop's element is changed by its name, which a chain's loop gives to read
        bool IsNamedEach(ForEachStatementSyntax loop) =>
            SayCopies && loop != null && model.GetDeclaredSymbol(loop) is ILocalSymbol each && mutableLocals.Contains(each) && (IsShared(each.Type) || IsDataClass(each.Type));

        // ---- A list by another name ----

        // The types of the lists, the arrays and the maps one of which may be in two places: one is put in a field or in another
        // list, or a method gives it. What shifts one of these may shift any other of its type
        readonly HashSet<ITypeSymbol> twoNames = new HashSet<ITypeSymbol>(SymbolEqualityComparer.Default);

        // ...and of those any line shifts
        readonly HashSet<ITypeSymbol> dataShifted = new HashSet<ITypeSymbol>(SymbolEqualityComparer.Default);

        void StudyNames(SyntaxTree tree, CachedModel m)
        {
            foreach (var place in InReach(tree, tree.All<ExpressionSyntax>()))
                if (place is IdentifierNameSyntax or MemberAccessExpressionSyntax or ElementAccessExpressionSyntax && IsPutSomewhere(place, m)
                    && m.GetTypeInfo(place).Type is ITypeSymbol type && IsShared(type) && m.GetSymbolInfo(place).Symbol is not INamedTypeSymbol)
                    twoNames.Add(type);
        }

        // Whether what stands here is put in a place of its own, by how it's written: a local that only names it isn't one
        static bool IsPutSomewhere(ExpressionSyntax e, CachedModel m)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax or CastExpressionSyntax or SwitchExpressionArmSyntax or SwitchExpressionSyntax
                || at.Parent is ConditionalExpressionSyntax either && either.Condition != at || at.Parent is BinaryExpressionSyntax both && both.IsKind(SyntaxKind.CoalesceExpression)
                || at.Parent is PostfixUnaryExpressionSyntax sure && sure.IsKind(SyntaxKind.SuppressNullableWarningExpression))
                at = at.Parent;
            switch (at.Parent)
            {
                case AssignmentExpressionSyntax set:
                    return set.Right == at;
                case EqualsValueClauseSyntax first:
                    return at != e || first.Parent is PropertyDeclarationSyntax;
                case ReturnStatementSyntax or ArrowExpressionClauseSyntax or LambdaExpressionSyntax or InitializerExpressionSyntax or YieldStatementSyntax or AnonymousObjectMemberDeclaratorSyntax:
                    return true;
                case ArgumentSyntax { Parent: TupleExpressionSyntax }:
                    return true;
                case ArgumentSyntax { Parent: BaseArgumentListSyntax { Parent: InvocationExpressionSyntax call } } given:
                    // (A method of the game's says itself where it puts what it's handed)
                    return m.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } } to && to.ContainingType?.SpecialType != SpecialType.System_Array
                        && call.ArgumentList.Arguments.IndexOf(given) is var number && number < to.Parameters.Length && IsShared(to.Parameters[number].Type);
            }
            return false;
        }

        // The types of the lists a place is found through, and whether the code has one by a name of its own
        List<(ITypeSymbol Type, bool Named)> NamedLists(ExpressionSyntax place)
        {
            StudyData();
            var lists = new List<(ITypeSymbol, bool)>();
            for (int guard = 0; place != null && guard < 16; guard++)
            {
                ExpressionSyntax under = null;
                foreach (var part in Chain(place))
                {
                    if (model.GetTypeInfo(part).Type is ITypeSymbol type && IsShared(type))
                        lists.Add((type, IsOwnName(part)));
                    if (model.GetSymbolInfo(part).Symbol is ILocalSymbol local)
                        under = NamesPlace(local);
                }
                place = under;
            }
            return lists;
        }

        // A parameter, or a local that can name any list
        bool IsOwnName(ExpressionSyntax e) => model.GetSymbolInfo(e).Symbol switch
        {
            IParameterSymbol => true,
            ILocalSymbol local => Reassigned(local) || NamesPlace(local) == null && !(BoundTo(local) is ExpressionSyntax bound && IsMade(bound)),
            _ => false,
        };

        // The type of the list a line shifts, `list.RemoveAt(0)`, `list[0] = other`. Null where `target` is another thing
        ITypeSymbol ShiftedList(ExpressionSyntax target, bool self) =>
            (self ? target : (target as ElementAccessExpressionSyntax)?.Expression) is ExpressionSyntax list && model.GetTypeInfo(list).Type is ITypeSymbol type && IsShared(type) ? type : null;

        void NoteShifted(DataEvent noted, ExpressionSyntax target, bool self)
        {
            if (!(ShiftedList(target, self) is ITypeSymbol type))
                return;
            noted.Shifted.Add(type);
            if (IsOwnName(self ? target : ((ElementAccessExpressionSyntax)target).Expression))
                noted.ShiftedByName.Add(type);
        }

        bool ShiftedByOther(DataEvent e, List<(ITypeSymbol Type, bool Named)> lists)
        {
            if (KnownOf(e) is not DataEvent known)
                return lists.Any(list => (list.Named || twoNames.Contains(list.Type)) && dataShifted.Contains(list.Type));
            return lists.Any(list => (list.Named || twoNames.Contains(list.Type) ? known.Shifted : known.ShiftedByName).Contains(list.Type, SymbolEqualityComparer.Default));
        }

        // Whether the element a statement takes out of its list, to change it and put it back, may be elsewhere by then
        bool ElementMoves(ExpressionSyntax e, DataTake plan)
        {
            var lists = plan.Steps.Where(step => step.IsElement).SelectMany(step => NamedLists(step.Each ? dataLoops[step.Alias].Source : step.Element.Expression)).ToList();
            return DataEvents(e.Ancestors().OfType<MemberDeclarationSyntax>().First()).Any(ran => e.Span.Contains(ran.Node.Span) && ShiftedByOther(ran, lists));
        }

        // Whether the dictionary's place a local is the name of (`MapSlot`) may have another list, or none, while it's read
        bool SlotMoves(InvocationExpressionSyntax call, ExpressionSyntax map, StatementSyntax insert, ILocalSymbol local)
        {
            var holders = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var counts = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            ArgumentSyntax worked = null;
            PlaceSymbols(map, holders, counts, ref worked);
            var lists = NamedLists(map);
            var none = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            bool reachable = holders.Any(s => IsKeptOutside(s) && dataMoved.Contains(s));
            return DataEvents(call.Ancestors().OfType<MemberDeclarationSyntax>().First()).Any(e => e.Node != call && insert?.Span.Contains(e.Node.Span) != true && (MayMove(e, holders, counts, none, reachable) || ShiftedByOther(e, lists))
                && NamesOf(local, call).Any(use => MayComeBefore(e.Node, call, use)));
        }

        // `foreach (var it in items.ToList()) items.Remove(it);`: the loop changes the list, so it goes over a copy
        bool IsLoopedCopy(SyntaxNode at, ExpressionSyntax source) =>
            at.Parent is CommonForEachStatementSyntax loop && source != null && IsDataClass(ElementOf(model.GetTypeInfo(source).Type)) && model.GetSymbolInfo(source is MemberAccessExpressionSyntax field ? field.Name : source).Symbol is ISymbol list && CollectionChanges(loop.Statement, list).Any();

        // What a line changes that no place names, `(open ? rows : others).AddRange(more);`, `Rows().Reverse();`: that list is the
        // match's own, and gets a name where the Purr of the line says it more than once
        bool NeedsName(ExpressionSyntax e) => SayCopies && !chainKept.ContainsKey(Strip(e)) && !(IsPlace(e) && Calm(e) && !SaysName(e)) && IsShared(model.GetTypeInfo(e).Type);

        // Whether what `e` is written as declares a name, as `(row ?? other).gems` does, so it's written once in a block
        static bool SaysName(ExpressionSyntax e) => e.DescendantNodesAndSelf().Any(node => node.IsKind(SyntaxKind.CoalesceExpression) || node is ConditionalAccessExpressionSyntax);

        // ...which `write` has for it, after the line that `line` is given
        T Named<T>(ExpressionSyntax e, System.Action<string> line, System.Func<T> write)
        {
            string name = FormLocal(Strip(e), "whose");
            line("mut var " + name + " = " + Expression(e) + ";");
            chainKept[Strip(e)] = name;
            try
            {
                return write();
            }
            finally
            {
                chainKept.Remove(Strip(e));
            }
        }

        // ...where a value stands
        string NamedValue(ExpressionSyntax e, System.Func<string> write)
        {
            const string begins = "purr_value {";
            string first = null, value = Named(e, line => first = line, write);
            return begins + "\n    " + first + (value.StartsWith(begins, System.StringComparison.Ordinal) ? value.Substring(begins.Length) : "\n    return " + value + ";\n}");
        }

        // `Rows()[^1]`, `(row ?? other).nums[^1] = 3`: `last` writes the list twice, so it gets a name first. What a block gives is
        // the element's value, so where the line changes the element itself the name is on the line before, if nothing of the
        // line comes before the list. Null where it can't have one
        string LastOfNamed(ElementAccessExpressionSyntax el, System.Func<string> last)
        {
            var type = model.GetTypeInfo(el.Expression).Type;
            if (!SayCopies || !IsText(type) && !IsObject(el.Expression, type))
                return null;
            ExpressionSyntax at = el;
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is MemberAccessExpressionSyntax part && part.Expression == at && model.GetTypeInfo(at).Type?.IsValueType == true)
                at = (ExpressionSyntax)at.Parent;
            // (An array's element is what a struct's own method changes; a List gives a copy of its)
            if (!IsWritten(at) && !(type is IArrayTypeSymbol && at != el && at.Parent is InvocationExpressionSyntax call && call.Expression == at))
                return NamedValue(el.Expression, last);
            return ahead != null && el.FirstAncestorOrSelf<ExpressionStatementSyntax>() is ExpressionStatementSyntax line && line.Expression.DescendantTokens().First(t => !t.IsKind(SyntaxKind.OpenParenToken)) == el.Expression.DescendantTokens().First(t => !t.IsKind(SyntaxKind.OpenParenToken))
                ? Named(el.Expression, ahead.Add, last) : null;
        }

        // `rows.AddRange(rows = Found())`: what's handed can put another list where the line has its own, which .NET had looked up by then
        bool LineMoves(ExpressionSyntax on, SeparatedSyntaxList<ArgumentSyntax> args) =>
            SayCopies && IsPlace(on) && !chainKept.ContainsKey(Strip(on)) && IsShared(model.GetTypeInfo(on).Type)
                && args.Any(a => model.GetTypeInfo(a.Expression).ConvertedType?.TypeKind != TypeKind.Delegate && !Calm(a) && GivenAnother(on, DataEvents(a), ofIdentity: true).Count > 0);

        // Nothing in the Purr of `new List<Row> { null, null }.IndexOf(row)`, or of two new lists a line picks from, says what
        // it's a list of, and nothing around it does either: a local does then
        string SaidOf(ExpressionSyntax made)
        {
            if (!SayCopies || said.Count > 0 && said.Contains(made) || !(made is BaseObjectCreationExpressionSyntax or ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax or ConditionalExpressionSyntax or SwitchExpressionSyntax))
                return null;
            SyntaxNode at = made;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            bool read = at.Parent switch
            {
                MemberAccessExpressionSyntax of => of.Expression == at,
                ElementAccessExpressionSyntax of => of.Expression == at,
                ConditionalAccessExpressionSyntax of => of.Expression == at,
                ForEachStatementSyntax each => each.Expression == at,
                BinaryExpressionSyntax two => two.IsKind(SyntaxKind.EqualsExpression) || two.IsKind(SyntaxKind.NotEqualsExpression),
                ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } => model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "ReferenceEquals", ContainingType: { SpecialType: SpecialType.System_Object } },
                _ => false,
            };
            // (A list of objects made there is one of values to Purr, which it can't look for one in)
            bool compares = at.Parent is BinaryExpressionSyntax or ArgumentSyntax or MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "IndexOf" or "LastIndexOf" or "Contains" or "Remove" } } };
            if (!read || !(model.GetTypeInfo(made).Type is ITypeSymbol type) || !IsShared(type) || IsBuilder(type) || !compares && !IsUnsaid(made))
                return null;
            string local = FormLocal(made, "made");
            said.Add(made);
            string value = Expression(made);
            said.Remove(made);
            return ValueOf(new List<string> { TypeName(type, made) + " " + local + " = " + value + ";" }, local);
        }

        // ...those that are being written so
        readonly HashSet<ExpressionSyntax> said = new HashSet<ExpressionSyntax>();

        // Whether the Purr of `e` is `[]`, `default`, `[default, []]`: a value with no type of its own
        bool IsUnsaid(ExpressionSyntax e)
        {
            switch (Strip(e))
            {
                case ConditionalExpressionSyntax either:
                    return IsUnsaid(either.WhenTrue) || IsUnsaid(either.WhenFalse);
                case SwitchExpressionSyntax picks:
                    return picks.Arms.Any(arm => IsUnsaid(arm.Expression));
                case ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax:
                    return ArrayElements(Strip(e))?.Expressions.All(IsUnsaid) != false;
                case BaseObjectCreationExpressionSyntax made when model.GetTypeInfo(made).Type is ITypeSymbol type && IsShared(type) && !IsBuilder(type):
                    // (A copy of one that's made there is that one: CopiedOf)
                    return !(made.ArgumentList?.Arguments.Any(a => IsShared(model.GetTypeInfo(a.Expression).Type)
                            && !(Strip(a.Expression) is BaseObjectCreationExpressionSyntax or ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax && IsUnsaid(a.Expression))) == true)
                        && (made.Initializer == null || made.Initializer.Expressions.All(one => one switch
                        {
                            AssignmentExpressionSyntax set => IsUnsaid(set.Right), // (`[1] = null`)
                            InitializerExpressionSyntax { Expressions: { Count: 2 } } pair => IsUnsaid(pair.Expressions[1]),
                            _ => IsUnsaid(one),
                        }));
                case BaseObjectCreationExpressionSyntax:
                    return false;
                default:
                    return NeedsItsType(e);
            }
        }

        // Whether `other` can be another name of the `on` a line changes: of one type, and nothing that's made there
        bool MayBeOne(ITypeSymbol other, ITypeSymbol on, ExpressionSyntax e) =>
            SayCopies && IsShared(on) && Same(other, on) && !(Strip(e) is BaseObjectCreationExpressionSyntax or ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax
                || Strip(e) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ToList" or "ToArray" or "ToHashSet" or "GetRange" or "FindAll" or "ConvertAll" } } } } made
                    && model.GetSymbolInfo(made).Symbol is { DeclaringSyntaxReferences: { Length: 0 } });

        // A list, a map or a class of the game's own, which is changed by any of its names
        static bool IsShareable(ITypeSymbol type) => IsShared(type) || IsDataClass(type);

        // Whether Purr has what `e` names as an object: a class of the game's own or a collection, but not one of a fixed length
        // ([Length]), which is a value, nor a StringBuilder, which is a text
        bool IsObject(ExpressionSyntax e, ITypeSymbol type) => SayCopies && IsShareable(type) && !IsBuilder(type) && FixedLength(e) == null;

        // `ReferenceEquals(row, other)`: whether both are one object. Purr's `==` says so, but of a class that has an `==` of its own
        string OneObject(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!SayCopies || method.Name != "ReferenceEquals" || method.ContainingType.SpecialType != SpecialType.System_Object)
                return null;
            var given = call.ArgumentList.Arguments.Select(a => a.Expression).ToArray();
            var types = given.Where(e => !IsNull(e)).Select(e => model.GetTypeInfo(e).Type).ToArray();
            if (types.Length == 0 || given.Any(e => !IsNull(e) && !IsObject(e, model.GetTypeInfo(e).Type)) || types.Any(type => !Same(type, types[0]) || type.GetMembers("op_Equality").Any()))
                return null;
            if (types.Length == 1 && IsThere(given.First(e => !IsNull(e)), false) is string none)
                return none;
            return "(" + string.Join(" == ", given.Select(e => IsNull(e) ? "default" : Strip(e) is BinaryExpressionSyntax or ConditionalExpressionSyntax or AssignmentExpressionSyntax ? "(" + Expression(e) + ")" : Expression(e))) + ")";
        }

        bool HasName(ExpressionSyntax e) => IsPlace(e) && Calm(e) || chainKept.ContainsKey(Strip(e));

        // How a local begins that is a name for what `e` gives: the line can change that by it
        string NamedAs(ExpressionSyntax e) => SayCopies && IsShared(model.GetTypeInfo(e).Type) ? "mut var " : "var ";

        // Whether `place` is in what a line picks or a method hands back, `Rows()[0]`, `(open ? row : other).cells[1]`: purrc
        // names that itself (compiler/src/named_check.inc)
        bool IsGiven(ExpressionSyntax place) => SayCopies && Strip(Chain(place).Last()) is var from && (from is InvocationExpressionSyntax || IsMadeThere(from));

        // Whether a helper is code of values, as a package's is: it's handed copies and gives them, and changes only what's `mut`.
        // Unity's and the text's are. What Unity itself changes by another name isn't among them, nor one that gives what it's
        // handed (UnityMaterial2DOr), nor a generic one, whose T can be a class of the game's. (UnityHeld's is what a query found)
        bool OfValues(string name, string code) => SayCopies && ofValues.IsMatch(name) && name != "UnityMaterial2DOr"
            && !unityClasses.Any(each => code.Contains("struct " + each + "\n")) && (name == "UnityHeld" || !generic.IsMatch(code));

        static readonly System.Text.RegularExpressions.Regex ofValues = new System.Text.RegularExpressions.Regex("^(Unity|Animator|Agent|Char|Text|Godot|Purr(Set|Clear)MeshCollider)");
        static readonly System.Text.RegularExpressions.Regex generic = new System.Text.RegularExpressions.Regex(@"^(struct |[\w.<>,?]+ )+\w+<\w+(, \w+)*>", System.Text.RegularExpressions.RegexOptions.Multiline);

        // The helpers that stand for a class of Unity's that code changes
        static readonly string[] unityClasses = { "UnityAnimationCurve", "UnityGradient", "UnityPhysicsMaterial2D", "UnityLink" };

        // What follows it is code of values (compiler/src/objects.h)
        string PlainCode() => SayCopies ? "\n// plain code:\n" : "";

        // The last line of the Purr then, by which purrc knows the file is of a language with objects (compiler/src/objects.h).
        // Purr's own structs and a package's, TrackedTransform and Godot.Rect2, are values wherever they are
        string PlainValues() => SayCopies ? "// plain values: " + string.Join(",", plainValues.Concat(unityStructs.Where(helpers.ContainsKey)).OrderBy(name => name, System.StringComparer.Ordinal)) + "\n" : "";
    }
}
