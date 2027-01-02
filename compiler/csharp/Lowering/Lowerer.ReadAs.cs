// C# read as the longer C# it stands for, before anything is lowered: a method named where LINQ or a list takes a
// function (`log.Any(char.IsDigit)`) as the lambda that calls it, `goto case` as the lines of the case it goes to, and a
// local function that uses what a method of the class has (`this`, the class's fields, another entity, the clock, a
// wait) as that method. Each is a pass over the compilation the pass before it gave, a message's calls the last
// (Identity.Sent), and is one the lowering alone reads: the game's C# is not changed, and a place in it is said again
// where the game's own text has it. A game that writes none of them costs a look at its tokens. What a pass can't
// read so is left as it is, and refused where the lowering meets it.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The passes that read a second name of an object as the place the object is kept at, which is how the match finds it where
        // it keeps values. Where two names are one object (Lowerer.Sharing.cs) the name is the object.
        static readonly HashSet<string> ReadsPlaces = new HashSet<string> { nameof(EachAsLoop), nameof(PutBackInPlace), nameof(ValuesAsPlaces), nameof(TakenOutOfLists), nameof(ListsAsPlaces) };

        // The compilation the lowering reads, null where it is the game's own.
        internal static SentMessages Read(Reading reading)
        {
            SentMessages all = null;
            bool shares = HasObjects(reading.Compilation);
            foreach (var pass in new Func<Reading, SentMessages>[] { CallsLeftOut, ListedAsMade, WordsAsNames, ConstantsCompared, NamedAsPlaced, CallablesAsCalls, ExtensionsAsCalls, CallbacksAsReads, MethodsAsLambdas, CasesGoneTo, LocalFunctionsAsMethods, InterfacesAsLists, EachAsLoop, ElementsAsNumbers, ElementsAsNumbers, SearchesHanded, SearchesHanded, NoneHanded, NoneAsTests, NoneAsTests, NoneAsTests, NoneAsTests, PutBackInPlace, ValuesAsPlaces, StoredAndUsed, TakenOutOfLists, ListsAsPlaces, Sent })
            {
                if (shares && ReadsPlaces.Contains(pass.Method.Name))
                    continue;
                reading.Cancel.ThrowIfCancellationRequested();
                var read = pass(reading);
                Did?.Invoke(pass.Method.Name + (read == null ? "" : ", which changed " + string.Join(", ", read.Trees.Values.Select(tree => System.IO.Path.GetFileName(tree.Item1.FilePath)))));
                if (read == null)
                    continue;
                reading.Goes(read.Compilation);
                // (A tree's text before this pass may be one an earlier pass wrote: Back goes through each)
                if (all != null)
                {
                    foreach (var tree in all.Trees)
                        read.Trees[tree.Key] = tree.Value;
                    foreach (var tree in all.Copies)
                        read.Copies[tree.Key] = tree.Value;
                }
                all = read;
            }
            return all;
        }

        // A change to a tree's text: what stands in place of `At`, in pieces, each written or copied from the text
        // (one written that stands for a part of the text has both).
        sealed class Rewrite
        {
            public TextSpan At;
            public bool OneLine;            // Copied without line breaks and comments: the lines after keep their numbers
            public readonly List<(string Text, TextSpan From)> Pieces = new List<(string, TextSpan)>();
            public Rewrite(TextSpan at, string text = null)
            {
                At = at;
                if (text != null)
                    Write(text);
            }
            public Rewrite Write(string text, TextSpan standsFor = default) { Pieces.Add((text, standsFor)); return this; }
            public Rewrite Copy(TextSpan from) { if (from.Length > 0) Pieces.Add((null, from)); return this; }
        }

        // `compilation` with each tree's changes made; null for none.
        static SentMessages Rewritten(Compilation compilation, Dictionary<SyntaxTree, List<Rewrite>> rewrites, CancellationToken cancel)
        {
            if (rewrites.Count == 0)
                return null;
            var read = new SentMessages();
            var written = compilation;
            foreach (var pair in rewrites)
            {
                var text = pair.Key.GetText(cancel);
                var changes = new List<TextChange>();
                var map = new List<(int, int, int, int)>();
                var copies = new List<(int At, int Length, int To, int ToLength)>();
                int moved = 0;
                foreach (var r in pair.Value.OrderBy(r => r.At.Start))
                {
                    var by = new StringBuilder();
                    foreach (var piece in r.Pieces)
                    {
                        string said = piece.Text ?? (r.OneLine ? OneLine(pair.Key, text, piece.From, cancel) : text.ToString(piece.From));
                        if (piece.From.Length > 0)
                            copies.Add((piece.From.Start, piece.From.Length, r.At.Start + moved + by.Length, said.Length));
                        by.Append(said);
                    }
                    changes.Add(new TextChange(r.At, by.ToString()));
                    map.Add((r.At.Start, r.At.Length, r.At.Start + moved, by.Length));
                    moved += by.Length - r.At.Length;
                }
                var again = pair.Key.WithChangedText(text.WithChanges(changes));
                read.Trees[again] = (pair.Key, map);
                read.Copies[again] = copies;
                written = written.ReplaceSyntaxTree(pair.Key, again);
            }
            read.Compilation = written;
            return read;
        }

        // A part of a text as long as it is, with a space for each line break and each letter of a comment.
        static string OneLine(SyntaxTree tree, SourceText text, TextSpan span, CancellationToken cancel)
        {
            var said = text.ToString(span).ToCharArray();
            foreach (var trivia in tree.GetRoot(cancel).DescendantTrivia(span))
                if (!trivia.IsKind(SyntaxKind.WhitespaceTrivia))
                    for (int i = Math.Max(trivia.SpanStart, span.Start); i < Math.Min(trivia.Span.End, span.End); i++)
                        said[i - span.Start] = ' ';
            return new string(said);
        }

        static void Add(Dictionary<SyntaxTree, List<Rewrite>> rewrites, SyntaxTree tree, Rewrite r)
        {
            if (!rewrites.TryGetValue(tree, out var list))
                rewrites[tree] = list = new List<Rewrite>();
            list.Add(r);
        }

        // `span` as a rewrite's pieces, with `inner` (changes inside it, in order) made.
        static void CopyWith(Rewrite to, TextSpan span, IEnumerable<Rewrite> inner)
        {
            int at = span.Start;
            foreach (var r in inner.Where(r => span.Contains(r.At)).OrderBy(r => r.At.Start))
            {
                to.Copy(TextSpan.FromBounds(at, r.At.Start));
                to.Pieces.AddRange(r.Pieces);
                at = r.At.End;
            }
            to.Copy(TextSpan.FromBounds(at, span.End));
        }

        // ---- `log.Any(char.IsDigit)` ----

        static readonly HashSet<string> TakesFunction = new HashSet<string>(StringComparer.Ordinal)
        {
            "Where", "Select", "SelectMany", "Any", "All", "Count", "LongCount", "First", "FirstOrDefault", "Last", "LastOrDefault", "Single", "SingleOrDefault",
            "Sum", "Min", "Max", "Average", "MinBy", "MaxBy", "OrderBy", "OrderByDescending", "ThenBy", "ThenByDescending", "TakeWhile", "SkipWhile", "DistinctBy",
            "GroupBy", "ToDictionary", "Aggregate", "Zip",
            "Find", "FindLast", "FindAll", "FindIndex", "FindLastIndex", "Exists", "TrueForAll", "ConvertAll", "RemoveAll", "RemoveWhere", "ForEach",
        };

        static bool NamesMethod(ExpressionSyntax e) => e is IdentifierNameSyntax || e is GenericNameSyntax || e is MemberAccessExpressionSyntax;

        static SentMessages MethodsAsLambdas(Reading reading)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            static bool candidate(InvocationExpressionSyntax call) => call.Expression is MemberAccessExpressionSyntax or MemberBindingExpressionSyntax
                && TakesFunction.Contains((call.Expression as MemberAccessExpressionSyntax)?.Name.Identifier.ValueText ?? ((MemberBindingExpressionSyntax)call.Expression).Name.Identifier.ValueText)
                && call.ArgumentList.Arguments.Any(a => NamesMethod(a.Expression));
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            var calls = compilation.SyntaxTrees.Where(tree => !IsShownTree(tree) && MayHaveAny(tree, TakesFunction)).SelectMany(tree => tree.All<InvocationExpressionSyntax>().Where(candidate)).ToList();
            if (calls.Count == 0)
                return null;
            var planner = reading.Planner();
            planner.BindAhead(calls.Select(call => call.FirstAncestorOrSelf<MemberDeclarationSyntax>()));
            foreach (var of in calls.GroupBy(call => call.SyntaxTree))
            {
                var tree = of.Key;
                var m = planner.ModelOf(tree);
                foreach (var call in of)
                {
                    if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol taking) || !(IsLinq(taking) || taking.ContainingType?.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic"
                        || taking.ContainingType?.SpecialType == SpecialType.System_Array))
                        continue;
                    foreach (var argument in call.ArgumentList.Arguments)
                    {
                        var e = argument.Expression;
                        if (!NamesMethod(e) || !(m.GetSymbolInfo(e).Symbol is IMethodSymbol named) || !(m.GetTypeInfo(e).ConvertedType is INamedTypeSymbol { DelegateInvokeMethod: IMethodSymbol invoked })
                            || invoked.Parameters.Any(p => p.RefKind != RefKind.None) || !IsPlain(e))
                            continue;
                        // (a simulated class's method handed in plain C# is a call of it, which Plain asks about)
                        if (!reading.InSimulatedFile(named) && !reading.MayRun(e))
                            continue;
                        int count = invoked.Parameters.Length;
                        var names = (count == 1 ? new[] { "item" } : count == 2 && taking.Name == "Aggregate" ? new[] { "total", "item" } : Enumerable.Range(1, count).Select(i => "item" + i)).ToList();
                        for (int i = 0; i < names.Count; i++)
                        {
                            string wanted = names[i];
                            for (int n = 2; m.LookupSymbols(e.SpanStart, name: names[i]).Length > 0; n++)
                                names[i] = wanted + n;
                        }
                        string list = string.Join(", ", names);
                        Add(rewrites, tree, new Rewrite(e.Span).Write((count == 1 ? list : "(" + list + ")") + " => ").Copy(e.Span).Write("(" + list + ")"));
                    }
                }
            }
            return Rewritten(compilation, rewrites, cancel);
        }

        // ---- `phase is Phase.Play` ----

        // C# reads what stands after an `is` as a type where it can be written as one, and as a constant where it names one:
        // `phase == Phase.Play`
        static SentMessages ConstantsCompared(Reading reading)
        {
            Dictionary<SyntaxTree, List<Rewrite>> rewrites = null;
            Lowerer planner = null;
            foreach (var tree in reading.Compilation.SyntaxTrees.Where(tree => !IsShownTree(tree) && MayHave(tree, "is")))
                foreach (var asked in tree.All<BinaryExpressionSyntax>())
                {
                    if (!asked.IsKind(SyntaxKind.IsExpression) || !(asked.Right is NameSyntax) || !reading.MayRun(asked))
                        continue;
                    planner ??= reading.Planner();
                    if (!(planner.ModelOf(tree).GetSymbolInfo(asked.Right).Symbol is IFieldSymbol { HasConstantValue: true } or ILocalSymbol { HasConstantValue: true }))
                        continue;
                    rewrites ??= new Dictionary<SyntaxTree, List<Rewrite>>();
                    // (`over == phase is Phase.End`: `==` is read from the left)
                    bool apart = asked.Parent is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.EqualsExpression or (int)SyntaxKind.NotEqualsExpression };
                    if (apart)
                        Add(rewrites, tree, new Rewrite(new TextSpan(asked.SpanStart, 0), "("));
                    Add(rewrites, tree, new Rewrite(asked.OperatorToken.Span).Write("==", asked.OperatorToken.Span));
                    if (apart)
                        Add(rewrites, tree, new Rewrite(new TextSpan(asked.Span.End, 0), ")"));
                }
            return rewrites == null ? null : Rewritten(reading.Compilation, rewrites, reading.Cancel);
        }

        // ---- `goto case Phase.Chase;` ----

        static SentMessages CasesGoneTo(Reading reading)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            static bool jumps(SyntaxNode n) => n.IsKind(SyntaxKind.GotoCaseStatement) || n.IsKind(SyntaxKind.GotoDefaultStatement);
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            Lowerer planner = null;
            foreach (var tree in compilation.SyntaxTrees)
            {
                if (IsShownTree(tree) || !MayHave(tree, "goto") || !tree.All<GotoStatementSyntax>().Any(jumps))
                    continue;
                planner ??= reading.Planner();
                var m = planner.ModelOf(tree);
                foreach (var sw in tree.All<SwitchStatementSyntax>())
                {
                    // (One in a switch inside another is read as its own switch's, and its text is then the outer's
                    // to copy: a goto of each at once is left to be refused)
                    var own = sw.DescendantNodes().Where(jumps).Cast<GotoStatementSyntax>().ToList();
                    if (own.Count == 0 || own.Any(j => j.Ancestors().TakeWhile(a => a != sw).Any(a => a is SwitchStatementSyntax || IsLoopOrFunction(a))) || !reading.MayRun(sw))
                        continue;
                    var written = own.Select(j => CaseGoneTo(sw, j, m, new List<SwitchSectionSyntax>())).ToList();
                    if (written.All(w => w != null))
                        foreach (var w in written)
                            Add(rewrites, tree, w);
                }
            }
            return Rewritten(compilation, rewrites, cancel);
        }

        // The lines of the case `jump` goes to, in its place; null where they can't be: a case that comes back to
        // itself (a loop), one that declares a local of the switch's, one nothing is known of.
        static Rewrite CaseGoneTo(SwitchStatementSyntax sw, GotoStatementSyntax jump, CachedModel m, List<SwitchSectionSyntax> through)
        {
            bool goesTo(SwitchLabelSyntax label)
            {
                if (jump.IsKind(SyntaxKind.GotoDefaultStatement))
                    return label is DefaultSwitchLabelSyntax;
                var value = label is CaseSwitchLabelSyntax c ? c.Value : label is CasePatternSwitchLabelSyntax { WhenClause: null, Pattern: ConstantPatternSyntax constant } ? constant.Expression : null;
                return value != null && m.GetConstantValue(value) is { HasValue: true } a && m.GetConstantValue(jump.Expression) is { HasValue: true } b
                    && (Equals(a.Value, b.Value) || a.Value is IConvertible && b.Value is IConvertible && !(a.Value is string) && !(b.Value is string) && Convert.ToDecimal(a.Value) == Convert.ToDecimal(b.Value));
            }
            var section = sw.Sections.FirstOrDefault(s => s.Labels.Any(goesTo));
            if (section == null || through.Contains(section) || jump.FirstAncestorOrSelf<SwitchSectionSyntax>() == section || section.Statements.Count == 0
                || section.Statements.Any(s => s is LocalDeclarationStatementSyntax || s is LocalFunctionStatementSyntax)
                || section.Statements.Any(s => !(s is BlockSyntax) && s.DescendantNodes(n => !(n is BlockSyntax)).Any(n => n is SingleVariableDesignationSyntax)))
                return null;
            through.Add(section);
            var inner = new List<Rewrite>();
            foreach (var next in section.Under<GotoStatementSyntax>().Where(g => !g.IsKind(SyntaxKind.GotoStatement)))
            {
                var again = CaseGoneTo(sw, next, m, through);
                if (again == null)
                    return null;
                inner.Add(again);
            }
            through.Remove(section);
            bool line = jump.Parent is SwitchSectionSyntax || jump.Parent is BlockSyntax;
            var written = new Rewrite(jump.Span, line ? null : "{ ");
            CopyWith(written, TextSpan.FromBounds(section.Statements.First().SpanStart, section.Statements.Last().Span.End), inner);
            return line ? written : written.Write(" }");
        }

        // ---- `int Twice(int a) => a * power;` inside a method ----

        static SentMessages LocalFunctionsAsMethods(Reading reading)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            Lowerer planner = null;
            foreach (var tree in compilation.SyntaxTrees)
            {
                if (IsShownTree(tree) || tree.All<LocalFunctionStatementSyntax>().Length == 0)
                    continue;
                planner ??= reading.Planner();
                planner.model = planner.ModelOf(tree);
                var ends = new Dictionary<TypeDeclarationSyntax, Rewrite>();
                foreach (var member in tree.Declared<MethodDeclarationSyntax>().Where(d => d.Under<LocalFunctionStatementSyntax>().Any() && reading.MayRun(d)))
                    planner.LocalsAsMethods(member, ends, r => Add(rewrites, tree, r));
            }
            return Rewritten(compilation, rewrites, cancel);
        }

        sealed class LocalMethod
        {
            public IMethodSymbol Symbol;
            public LocalFunctionStatementSyntax Syntax;
            public string Name;
            // What it reads of the method's locals and parameters, in the order they are declared, and those it changes
            public List<ISymbol> Captures = new List<ISymbol>();
            public readonly HashSet<ISymbol> Changed = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            public readonly List<IMethodSymbol> Calls = new List<IMethodSymbol>();
            public bool Needs, Not;
        }

        void LocalsAsMethods(MethodDeclarationSyntax member, Dictionary<TypeDeclarationSyntax, Rewrite> ends, Action<Rewrite> change)
        {
            if (!(member.Parent is TypeDeclarationSyntax type) || !(model.GetDeclaredSymbol(member) is IMethodSymbol around) || around.IsGenericMethod
                || !(type is ClassDeclarationSyntax || type is StructDeclarationSyntax) || IsScriptClass(around.ContainingType) && !IsIdentity(around.ContainingType)
                || Has(around, "View") || Has(around, "Local") || Has(around, "ViewCall"))
                return;
            var all = new List<LocalMethod>();
            foreach (var lf in member.Under<LocalFunctionStatementSyntax>())
                if (model.GetDeclaredSymbol(lf) is IMethodSymbol symbol)
                    all.Add(new LocalMethod { Symbol = symbol, Syntax = lf });
            LocalMethod of(ISymbol s) => s == null ? null : all.FirstOrDefault(f => Same(f.Symbol, s.OriginalDefinition));
            foreach (var f in all)
                StudyLocal(f, member);
            // One called by a method made of another is one too, and so is one that calls it (a method of the class's
            // is then what it uses); what each reads, those it calls hand on
            for (bool more = true; more;)
            {
                more = false;
                foreach (var f in all)
                    foreach (var called in f.Calls.Select(of).Where(c => c != null))
                    {
                        if (f.Needs != called.Needs)
                            f.Needs = called.Needs = more = true;
                        if (f.Not != called.Not)
                            f.Not = called.Not = more = true;
                        foreach (var captured in called.Captures)
                        {
                            if (!f.Captures.Contains(captured, SymbolEqualityComparer.Default))
                            {
                                f.Captures.Add(captured);
                                more = true;
                            }
                            if (called.Changed.Contains(captured) && f.Changed.Add(captured))
                                more = true;
                        }
                    }
            }
            foreach (var f in all)
            {
                f.Captures = f.Captures.OrderBy(s => s.Locations.FirstOrDefault()?.SourceSpan.Start ?? 0).ToList();
                f.Not |= f.Captures.Any(c => CapturedType(c) is var t && (t == null || t.IsAnonymousType || t.TypeKind == TypeKind.Error))
                    // `ref` needs a value there already, and an iterator takes none
                    || f.Changed.Any(c => IsEnumerator(f.Symbol.ReturnType) || c is ILocalSymbol l && l.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: null });
            }
            // (Said of all of a family where it is said of one)
            for (bool more = true; more;)
            {
                more = false;
                foreach (var f in all)
                    foreach (var called in f.Calls.Select(of).Where(c => c != null && c.Not != f.Not))
                        f.Not = called.Not = more = true;
            }
            var made = all.Where(f => f.Needs && !f.Not).ToList();
            if (made.Count == 0)
                return;
            foreach (var f in made)
            {
                string wanted = around.Name + "_" + f.Syntax.Identifier.ValueText;
                f.Name = wanted;
                for (int n = 2; compilation.GetSymbolsWithName(f.Name, SymbolFilter.TypeAndMember).Any() || made.Any(o => o != f && o.Name == f.Name); n++)
                    f.Name = wanted + n;
            }
            // Each call names the method, and hands it what it read first
            var calls = new List<Rewrite>();
            foreach (var id in member.Under<IdentifierNameSyntax>())
                if (made.FirstOrDefault(f => Same(f.Symbol, model.GetSymbolInfo(id).Symbol?.OriginalDefinition)) is LocalMethod f)
                {
                    calls.Add(new Rewrite(id.Span).Write(f.Name, id.Span));
                    if (f.Captures.Count > 0)
                    {
                        var arguments = ((InvocationExpressionSyntax)id.Parent).ArgumentList;
                        calls.Add(new Rewrite(new TextSpan(arguments.OpenParenToken.Span.End, 0), string.Join(", ", f.Captures.Select(c => (f.Changed.Contains(c) ? "ref " : "") + c.Name)) + (arguments.Arguments.Count > 0 ? ", " : "")));
                    }
                }
            foreach (var r in calls.Where(r => !made.Any(f => f.Syntax.Span.Contains(r.At))))
                change(r);
            if (!ends.TryGetValue(type, out var end))
            {
                ends[type] = end = new Rewrite(new TextSpan(type.CloseBraceToken.SpanStart, 0));
                change(end);
            }
            int at = type.CloseBraceToken.SpanStart;
            foreach (var f in made)
            {
                var lf = f.Syntax;
                end.Write((around.IsStatic ? "static " : "") + (lf.Modifiers.Any(SyntaxKind.UnsafeKeyword) ? "unsafe " : ""));
                end.Copy(lf.ReturnType.Span).Write(" ").Write(f.Name, lf.Identifier.Span).Copy(lf.TypeParameterList?.Span ?? default).Write("(");
                end.Write(string.Join(", ", f.Captures.Select(c => (f.Changed.Contains(c) ? "ref " : "") + CapturedType(c).ToMinimalDisplayString(model, at) + " " + c.Name)));
                if (f.Captures.Count > 0 && lf.ParameterList.Parameters.Count > 0)
                    end.Write(", ");
                CopyWith(end, TextSpan.FromBounds(lf.ParameterList.OpenParenToken.Span.End, lf.Span.End), calls);
                end.Write("\n");
                change(new Rewrite(lf.Span));
            }
        }

        static ITypeSymbol CapturedType(ISymbol captured) => (captured as ILocalSymbol)?.Type ?? (captured as IParameterSymbol)?.Type;

        // What a local function reads around it, and whether it uses what only a method of the class has (`Needs`), or
        // can't be one (`Not`): then it is what it was, a function of the simulation's or refused (Forms.Functions).
        void StudyLocal(LocalMethod f, MethodDeclarationSyntax member)
        {
            var lf = f.Syntax;
            f.Not = f.Symbol.IsAsync || lf.AttributeLists.Count > 0
                || lf.Ancestors().TakeWhile(a => a != member).Any(a => a is LocalFunctionStatementSyntax) || lf.DescendantNodes().Any(n => n is LocalFunctionStatementSyntax);
            bool view(SyntaxNode n) => n.Ancestors().TakeWhile(a => a != member).Any(a => a is InvocationExpressionSyntax { Expression: IdentifierNameSyntax { Identifier: { ValueText: "View" } } });
            bool ours = IsIdentity(model.GetDeclaredSymbol(member)?.ContainingType);
            f.Needs = IsEnumerator(f.Symbol.ReturnType) && lf.DescendantNodes().Any(n => n is YieldStatementSyntax);
            foreach (var node in lf.DescendantNodes())
            {
                switch (node)
                {
                    case ThisExpressionSyntax _:
                    case BaseExpressionSyntax _:
                        f.Needs = true;
                        break;
                    case InvocationExpressionSyntax call:
                        if (call.Expression is IdentifierNameSyntax { Identifier: { ValueText: "View" } })
                            f.Not = true; // (A line this machine shows stays where the generator finds it)
                        if (model.GetSymbolInfo(call).Symbol is IMethodSymbol callee && (ApiOf(callee) != Api.None || IsMaking(callee)))
                            f.Needs = true;
                        break;
                }
                if (!(node is SimpleNameSyntax id))
                    continue;
                var symbol = model.GetSymbolInfo(id).Symbol;
                if (symbol is IMethodSymbol { MethodKind: MethodKind.LocalFunction } local)
                {
                    if (!Same(local.OriginalDefinition, f.Symbol))
                        f.Calls.Add(local.OriginalDefinition);
                    continue;
                }
                if (NamesArgument(id) && symbol is IParameterSymbol)
                    continue;
                if ((symbol is ILocalSymbol || symbol is IParameterSymbol) && !Inside(symbol, lf))
                {
                    if (!f.Captures.Contains(symbol, SymbolEqualityComparer.Default))
                        f.Captures.Add(symbol);
                    var type = CapturedType(symbol);
                    f.Needs |= IsIdentity(type) || IsComponentType(type) || IsUnityOwn(type);
                    if (LocalChanged(lf, symbol, type))
                        f.Changed.Add(symbol);
                    continue;
                }
                if (symbol == null)
                    continue;
                if (ours && (IsMatchClock(symbol) || IsUnityTime(symbol.ContainingType)))
                    f.Needs = true;
                if (!symbol.IsStatic && (symbol is IFieldSymbol || symbol is IPropertySymbol || symbol is IEventSymbol || symbol is IMethodSymbol { MethodKind: MethodKind.Ordinary })
                    && !(id.Parent is MemberAccessExpressionSyntax access && access.Name == id) && !(id.Parent is MemberBindingExpressionSyntax) && !(id.Parent is NameColonSyntax)
                    && !(id.Parent is AssignmentExpressionSyntax set && set.Left == id && SetsMember(set)))
                    f.Needs = true;
            }
            // Each use of it is a call, and none is in a line this machine shows
            foreach (var id in member.Under<SimpleNameSyntax>())
                if (Same(model.GetSymbolInfo(id).Symbol?.OriginalDefinition, f.Symbol)
                    && (view(id) || !(id is IdentifierNameSyntax) || !(id.Parent is InvocationExpressionSyntax used && used.Expression == id)))
                    f.Not = true;
        }

        // Whether a local function changes what it reads around it, so that a method takes it by `ref`: a value written
        // or changed by a call on it, a list or an object only where the local is given another.
        bool LocalChanged(SyntaxNode body, ISymbol captured, ITypeSymbol type)
        {
            bool value = type == null || type.IsValueType;
            foreach (var target in Writes(body))
                if (Same(model.GetSymbolInfo(value ? Root(target) : Strip(target)).Symbol, captured))
                    return true;
            return value && body.Under<InvocationExpressionSyntax>().Any(c => c.Expression is MemberAccessExpressionSyntax on
                && Same(model.GetSymbolInfo(Root(on.Expression)).Symbol, captured) && model.GetSymbolInfo(c).Symbol is IMethodSymbol m && Changes(m, on.Expression));
        }
    }
}
