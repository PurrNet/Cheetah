// A collection expression, C# 12's `[...]`, read as the collection it makes where it is written:
//
//     [Export] public Node3D[] Points = [];       new Node3D[] { }
//     List<int> costs = [1, 2, 4];                new List<int> { 1, 2, 4 }
//     HashSet<int> seen = [];                     new HashSet<int>()
//     order = [..order, id];                      order.Concat(new int[] { id }).ToList()
//     int[] copy = [..costs];                     costs.ToArray()
//
// C# takes its type from where it goes, and so does this: what is only read through an interface (`IReadOnlyList<int>`)
// is a list. It is the first of the passes that write another form, so no other has to know this one. One that goes where
// the simulation has no such collection (a `Span<int>`) is left as it is, and refused (Forms, NoFormOf).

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
        // Roslyn's numbers for them: the analyzer is built against Unity's oldest compiler, which has no names for them
        const int CollectionExpression = 9076, SpreadElement = 9078;

        static SentMessages ListedAsMade(Reading reading)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            Lowerer planner = null;
            foreach (var tree in compilation.SyntaxTrees)
            {
                if (IsShownTree(tree))
                    continue;
                bool linq = false;
                foreach (var listed in tree.OfKind(CollectionExpression).Cast<ExpressionSyntax>().OrderByDescending(e => e.SpanStart)) // One before the one it's an element of
                {
                    cancel.ThrowIfCancellationRequested();
                    if (!MayFill(listed, reading))
                        continue;
                    planner ??= reading.Planner();
                    var inner = rewrites.TryGetValue(tree, out var done) ? done.Where(r => listed.Span.Contains(r.At)).ToList() : new List<Rewrite>();
                    if (!(Made(listed, planner.ModelOf(tree), compilation, inner, ref linq) is Rewrite made))
                        continue;
                    if (inner.Count > 0)
                        done.RemoveAll(inner.Contains);
                    Add(rewrites, tree, made);
                }
                if (linq && UsingLinq(tree, cancel) is Rewrite named)
                    Add(rewrites, tree, named);
            }
            return Rewritten(compilation, rewrites, cancel);
        }

        // Whether the simulation may have what is made at `at`. What a field or a property begins with is made with its
        // object, whoever names it; a node's or a component's that isn't simulated is never the simulation's
        static bool MayFill(ExpressionSyntax at, Reading reading)
        {
            var member = at.FirstAncestorOrSelf<MemberDeclarationSyntax>();
            if (!(member is FieldDeclarationSyntax || member is PropertyDeclarationSyntax { Initializer: EqualsValueClauseSyntax begins } && begins.Span.Contains(at.Span)))
                return reading.MayRun(at);
            if (reading.IsSimulatedFile(at.SyntaxTree) || member.Modifiers.Any(SyntaxKind.StaticKeyword))
                return true;
            var type = member.Parent is TypeDeclarationSyntax declares ? reading.Planner().ModelOf(at.SyntaxTree).GetDeclaredSymbol((SyntaxNode)declares) as INamedTypeSymbol : null;
            for (var t = type?.BaseType; t != null; t = t.BaseType)
                if (t.Name == "Node" && IsGodot(t) || t.Name == "Component" && IsUnity(t))
                    return false;
            return true;
        }

        // The collection made in `listed`'s place, with `inner` (those among its elements) made; null where it stays as it is.
        static Rewrite Made(ExpressionSyntax listed, CachedModel m, Compilation compilation, List<Rewrite> inner, ref bool linq)
        {
            if (!(MadeInto(listed, m, compilation, out var whole) is ITypeSymbol type))
                return null;
            string Said(ITypeSymbol said) => said.ToMinimalDisplayString((SemanticModel)m, listed.SpanStart);
            var element = type is IArrayTypeSymbol array ? array.ElementType : ((INamedTypeSymbol)type).TypeArguments[0];
            var elements = listed.ChildNodes().ToList();
            int open = listed.GetFirstToken().Span.End, close = listed.GetLastToken().SpanStart;
            var made = new Rewrite(whole.Span);
            if (!elements.Any(e => e.RawKind == SpreadElement))
            {
                // (What is between the brackets is kept whole: the lines after keep their numbers)
                made.Write("new " + Said(type) + (elements.Count == 0 && !(type is IArrayTypeSymbol) ? "()" : " {"));
                CopyWith(made, TextSpan.FromBounds(open, close), inner);
                return elements.Count == 0 && !(type is IArrayTypeSymbol) ? made : made.Write(" }");
            }
            // With a spread, a chain: each run of elements an array of them, and each spread what it goes through
            string end = type is IArrayTypeSymbol ? "ToArray" : type.Name == "HashSet" ? "ToHashSet" : type.Name == "List" ? "ToList" : null;
            if (end == null)
                return null;
            // (a chain joins at its start, and only lists and what is kept as one: any other part is made a list first)
            bool joins = elements.Count > 1;
            var spreads = elements.Where(e => e.RawKind == SpreadElement).Select(e => e.ChildNodes().OfType<ExpressionSyntax>().First()).ToList();
            var holds = spreads.Select(e => ElementGiven(m.GetTypeInfo(e).Type)).ToList();
            if (holds.Any(held => held == null))
                return null;
            // (C#'s own conversion of each: a list of a class under the element's is one of it, and a number is made the other)
            string of = holds.Any(held => !Same(held, element) && held.IsReferenceType) ? "<" + Said(element) + ">" : "";
            string item = "item";
            for (int n = 2; m.LookupSymbols(listed.SpanStart, name: item).Length > 0; n++)
                item = "item" + n;
            string run = "new " + Said(compilation.CreateArrayTypeSymbol(element)) + " {";
            int at = open;
            for (int i = 0; i < elements.Count; i++)
            {
                bool first = i == 0, spread = elements[i].RawKind == SpreadElement;
                bool begins = !spread && (first || elements[i - 1].RawKind == SpreadElement), ends = !spread && (i + 1 == elements.Count || elements[i + 1].RawKind == SpreadElement);
                if ((spread || begins) && !first)
                    made.Write(".Concat" + of + "(");
                if (begins)
                    made.Write(run);
                // (comments and line breaks before it are kept)
                made.Copy(TextSpan.FromBounds(at, elements[i].SpanStart));
                var value = elements[i].ChildNodes().OfType<ExpressionSyntax>().First();
                bool alone = !spread || value is SimpleNameSyntax || value is MemberAccessExpressionSyntax || value is InvocationExpressionSyntax || value is ElementAccessExpressionSyntax || value is ParenthesizedExpressionSyntax
                    || inner.Any(r => r.At == value.Span);
                if (!alone)
                    made.Write("(");
                CopyWith(made, value.Span, inner);
                if (!alone)
                    made.Write(")");
                if (spread)
                {
                    var given = m.GetTypeInfo(value).Type;
                    bool cast = ElementGiven(given) is ITypeSymbol held && !Same(held, element) && !held.IsReferenceType;
                    if (cast)
                        made.Write(".Select(" + item + " => (" + Said(element) + ")" + item + ")");
                    if (joins && (cast || !(IsKeptCollection(given) || IsQueue(given) || IsStack(given))))
                        made.Write(".ToList(" + ListedMark + ")");
                }
                if (ends)
                    made.Write(" }" + ListedMark);
                else if (!spread)
                    made.Write(",");
                if ((spread || ends) && (spread ? !first : elements.Take(i).Any(e => e.RawKind == SpreadElement)))
                    made.Write(")");
                // (after its comma, whose place the lines above have taken)
                at = elements[i].Span.End;
                var after = elements[i].GetLastToken().GetNextToken();
                if (after.IsKind(SyntaxKind.CommaToken) && after.SpanStart < close)
                {
                    made.Copy(TextSpan.FromBounds(at, after.SpanStart));
                    at = after.Span.End;
                }
            }
            linq = true;
            // (Each in turn, as C# makes a set, and a list or an array with a spread that doesn't say how many it has)
            bool inTurn = joins && (end == "ToHashSet" || !spreads.All(e => Counted(m.GetTypeInfo(e).Type)));
            return made.Copy(TextSpan.FromBounds(at, close)).Write("." + end + of + "(" + (inTurn ? ListedInTurn : ListedMark) + ")");
        }

        // In the call that ends such a chain, which the code doesn't have: what is said of it is said of the `[..]`. After
        // each array of its own items too
        const string ListedMark = "/*[..]*/", ListedInTurn = "/*[..] in turn*/";

        static bool OfListed(InvocationExpressionSyntax end) => end != null && end.ArgumentList.OpenParenToken.TrailingTrivia.ToString() is ListedMark or ListedInTurn;

        // Whether a sequence says how many it has.
        static bool Counted(ITypeSymbol type)
        {
            if (type is IArrayTypeSymbol || type?.SpecialType == SpecialType.System_String || type?.TypeKind == TypeKind.Interface && type.AllInterfaces.Any(Counted))
                return true;
            for (; type != null; type = type.BaseType)
                if (type.GetMembers().Any(member => member is IPropertySymbol { IsStatic: false, Name: "Count" or "Length" }))
                    return true;
            return false;
        }

        // The collection C# makes of `listed`: the one it goes into, and a list for an interface. Null for one the
        // simulation has none of. `whole`: `listed`, with the cast that says its type (`(List<int>)[1]`).
        static ITypeSymbol MadeInto(ExpressionSyntax listed, CachedModel m, Compilation compilation, out ExpressionSyntax whole)
        {
            whole = listed;
            ExpressionSyntax at = listed;
            var into = m.GetTypeInfo(at).ConvertedType;
            while (into == null && at.Parent is ParenthesizedExpressionSyntax around)
                into = m.GetTypeInfo(at = around).ConvertedType;
            if (into == null && at.Parent is CastExpressionSyntax cast)
            {
                into = m.GetTypeInfo(cast.Type).Type;
                whole = cast;
            }
            if (into is IArrayTypeSymbol { Rank: 1 })
                return into;
            if (!(into is INamedTypeSymbol { TypeArguments: { Length: > 0 } } named) || named.TypeKind == TypeKind.Error)
                return null;
            string space = named.ContainingNamespace?.ToDisplayString();
            if (named.TypeKind == TypeKind.Interface)
                return space == "System.Collections.Generic" && named.TypeArguments.Length == 1 && compilation.GetTypeByMetadataName("System.Collections.Generic.List`1") is INamedTypeSymbol list ? list.Construct(named.TypeArguments[0]) : null;
            return named.TypeKind == TypeKind.Class && space is "System.Collections.Generic" or "Godot.Collections" ? named : null;
        }

        // Why one is left as it is, and what to write.
        string ListedRefused(ExpressionSyntax listed)
        {
            if (MadeInto(listed, model, compilation, out _) is ITypeSymbol made && IsGodotCollections(made))
                return $"`{Short(listed)}` can't make {Described(made)} with a spread (`..`) in simulated code. Write each item in it: `[a, b]`.";
            var into = model.GetTypeInfo(listed).ConvertedType;
            return $"`{Short(listed)}` can't make {(into == null ? "this" : Described(into))} in simulated code. Use a List, an array or a HashSet: `List<int> items = [1, 2];`";
        }

        // What a `foreach` over a collection gives, null for one that isn't of one type.
        static ITypeSymbol ElementGiven(ITypeSymbol type)
        {
            if (type is IArrayTypeSymbol array)
                return array.Rank == 1 ? array.ElementType : null;
            static bool Gives(INamedTypeSymbol face) => face.OriginalDefinition.SpecialType == SpecialType.System_Collections_Generic_IEnumerable_T;
            return type is INamedTypeSymbol named && Gives(named) ? named.TypeArguments[0] : type?.AllInterfaces.FirstOrDefault(Gives)?.TypeArguments[0];
        }

        // `using System.Linq;` for a file that a chain is written into, on its first line; null where the file has it.
        static Rewrite UsingLinq(SyntaxTree tree, System.Threading.CancellationToken cancel)
        {
            var unit = (CompilationUnitSyntax)tree.GetRoot(cancel);
            return unit.DescendantNodes(InTypes).OfType<UsingDirectiveSyntax>().Any(u => u.Name?.ToString() == "System.Linq" && u.Alias == null) ? null
                : new Rewrite(new TextSpan(unit.Externs.LastOrDefault()?.Span.End ?? unit.GetFirstToken().SpanStart, 0), " using System.Linq; ");
        }
    }
}
