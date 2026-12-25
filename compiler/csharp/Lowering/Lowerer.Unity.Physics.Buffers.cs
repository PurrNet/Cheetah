// Unity's NonAlloc queries in simulated code (Physics.OverlapSphereNonAlloc, RaycastNonAlloc and the five others).
// The array the code keeps for one (`static readonly Collider[] buffer = new Collider[32];`, a field of any class, or
// a local) is no state of the match: in each method that calls the query it's the method's own list, empty where the
// method starts (or where the local is declared), which the call fills with what the query found, the first as many
// as the array is long, returning how many. The code reads one of it (`buffer[i]`) below the call, in the same method,
// and its `Length`, the array's, anywhere. A read anywhere else (another method, a later tick: what it would hold is
// another call's), a `foreach` over the whole array, a write, or the array handed on is refused with the line to
// write.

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
        // A query of Physics' that fills an array it's handed (its `results`)
        static bool IsNonAllocQuery(IMethodSymbol method) =>
            method != null && method.IsStatic && IsUnityPhysics(method.ContainingType) && method.Name.EndsWith("NonAlloc", StringComparison.Ordinal);

        // The array one fills: a Collider[] or a RaycastHit[]
        static bool IsBufferType(ITypeSymbol type) =>
            type is IArrayTypeSymbol array && array.Rank == 1 && array.ElementType is INamedTypeSymbol element
            && (element.Name == "Collider" && IsUnity(element) || IsRaycastHit(element));

        // A field or a local a NonAlloc query fills: its length, from where it's made, and why it can't be the method's
        // own list, with what to write (null where it can)
        sealed class QueryBuffer
        {
            public ISymbol Symbol;
            public int Length;
            public string Refused;
        }

        Dictionary<ISymbol, QueryBuffer> queryBuffers;

        // Every field and local of the game a NonAlloc query of Physics' fills, found once
        Dictionary<ISymbol, QueryBuffer> QueryBuffers()
        {
            if (queryBuffers != null)
                return queryBuffers;
            queryBuffers = new Dictionary<ISymbol, QueryBuffer>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees())
            {
                if (tree.GetText().ToString().IndexOf("NonAlloc", StringComparison.Ordinal) < 0)
                    continue;
                CachedModel m = null;
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    // By how it's spelled first: most games call none
                    var name = call.Expression is MemberAccessExpressionSyntax access ? access.Name : call.Expression as SimpleNameSyntax;
                    if (name == null || !name.Identifier.ValueText.EndsWith("NonAlloc", StringComparison.Ordinal))
                        continue;
                    m ??= ModelOf(tree);
                    if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsNonAllocQuery(method) || !(ResultsOf(call, method)?.Expression is ExpressionSyntax results))
                        continue;
                    if (BufferSymbol(results, m) is ISymbol symbol && !queryBuffers.ContainsKey(symbol))
                        queryBuffers[symbol] = MadeBuffer(symbol, method);
                }
            }
            return queryBuffers;
        }

        // The argument a NonAlloc query is handed its array in
        static ArgumentSyntax ResultsOf(InvocationExpressionSyntax call, IMethodSymbol method) =>
            call.ArgumentList.Arguments.FirstOrDefault(a => ParameterOf(a, method)?.Name == "results");

        // The field or local an expression names, where it's typed as a buffer: `buffer`, `this.buffer`, `Units.buffer`
        static ISymbol BufferSymbol(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            if (e is MemberAccessExpressionSyntax through && !(Strip(through.Expression) is ThisExpressionSyntax) && !(m.GetSymbolInfo(through.Expression).Symbol is ITypeSymbol))
                return null;
            if (!(e is IdentifierNameSyntax) && !(e is MemberAccessExpressionSyntax))
                return null;
            var symbol = m.GetSymbolInfo(e).Symbol;
            var type = symbol is IFieldSymbol field ? field.Type : symbol is ILocalSymbol local ? local.Type : null;
            return type != null && IsBufferType(type) ? symbol : null;
        }

        // A buffer's length, from where it's made (`new Collider[32]`), and what keeps it from being the method's own list
        QueryBuffer MadeBuffer(ISymbol symbol, IMethodSymbol query)
        {
            var buffer = new QueryBuffer { Symbol = symbol };
            var type = symbol is IFieldSymbol f ? f.Type : ((ILocalSymbol)symbol).Type;
            string element = ((IArrayTypeSymbol)type).ElementType.Name;
            string made = $"`{(symbol is IFieldSymbol ? "static readonly " : "")}{element}[] {symbol.Name} = new {element}[16];`";
            if (symbol is IFieldSymbol field && Serialized(field, null))
            {
                buffer.Refused = $"`{symbol.Name}` needs a fixed length, but the Inspector can change it. Make it private, or write {made}.";
                return buffer;
            }
            var declarator = symbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() as VariableDeclaratorSyntax;
            if (declarator?.Initializer?.Value is ArrayCreationExpressionSyntax creation && MadeLength(creation, ModelOf(declarator.SyntaxTree)) is int length)
            {
                buffer.Length = length;
                return buffer;
            }
            buffer.Refused = $"`{symbol.Name}` needs a fixed length. Write {made}.";
            return buffer;
        }

        // The length an array is made with, where it's a number known where the game is compiled (`new Collider[32]`), or null
        static int? MadeLength(ArrayCreationExpressionSyntax creation, CachedModel m) =>
            creation.Initializer == null && creation.Type.RankSpecifiers.Count == 1 && creation.Type.RankSpecifiers[0].Sizes.Count == 1
            && m.GetConstantValue(creation.Type.RankSpecifiers[0].Sizes[0]) is var size && size.HasValue && size.Value is int length && length > 0
                ? length
                : (int?)null;

        // The buffer a symbol is, or null
        QueryBuffer BufferOf(ISymbol symbol) =>
            (symbol is IFieldSymbol || symbol is ILocalSymbol) && QueryBuffers().Count > 0 && QueryBuffers().TryGetValue(symbol, out var buffer) ? buffer : null;

        // What a buffer is in the lowered code: the method's own list, by its name
        static string BufferName(QueryBuffer buffer) => buffer.Symbol.Name;

        // The type of a buffer's list: the entities its colliders are, or Unity's RaycastHit
        string BufferElement(QueryBuffer buffer) =>
            IsRaycastHit(((IArrayTypeSymbol)(buffer.Symbol is IFieldSymbol f ? f.Type : ((ILocalSymbol)buffer.Symbol).Type)).ElementType) ? UnityRaycastHit() : "Entity";

        // Whether an expression is a buffer, one of it or its `Length` (`buffer`, `this.buffer`, `buffer[i]`,
        // `buffer.Length`): the simulation's, which the lowering reads or refuses, never Unity's object (Identity.Shown)
        bool NamesBuffer(ExpressionSyntax e, CachedModel m)
        {
            if (QueryBuffers().Count == 0)
                return false;
            e = Strip(e);
            if (e is ElementAccessExpressionSyntax element)
                e = Strip(element.Expression);
            else if (e is MemberAccessExpressionSyntax member && member.Name.Identifier.ValueText == "Length" && BufferSymbol(member.Expression, m) != null)
                e = Strip(member.Expression);
            return BufferOf(BufferSymbol(e, m)) != null;
        }

        // ---- Where code names one ----

        // A name of a buffer (`buffer`, `this.buffer`) in lowered code: one of it read below the call that fills it, in
        // the same method; anything else refused. Null where `at` names no buffer
        string BufferUse(ExpressionSyntax at, ISymbol symbol)
        {
            if (!(BufferOf(symbol) is QueryBuffer buffer))
                return null;
            // Handed to the query that fills it: what it's filled with is the call's (PhysicsCall, HeldBuffer)
            if (at.Parent is ArgumentSyntax handed && handed.Parent?.Parent is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol query
                && IsNonAllocQuery(query) && ResultsOf(call, query) == handed)
                return BufferName(buffer);
            if (buffer.Refused != null)
                return BufferName(buffer); // (said where the query is called)
            if (at.Parent is ElementAccessExpressionSyntax element && element.Expression == at)
            {
                if (ChangesPlace(at, model))
                    return RefuseAt(element, "PCS0533", $"Query results are read-only. Copy it to a local first: `var hit = {element};`.");
                if (FilledAbove(element, symbol, out string why))
                    return BufferName(buffer);
                return RefuseAt(element, "PCS0533", $"`{symbol.Name}` has no results here: {why}. Call the query earlier in this method.");
            }
            if (at.Parent is ForEachStatementSyntax loop && loop.Expression == at)
                return RefuseAt(at, "PCS0533", $"`foreach` would also visit old entries of `{symbol.Name}`. Loop up to the count the query returns: `for (int i = 0; i < count; i++)`.");
            return RefuseAt(at, "PCS0533", $"`{symbol.Name}` can only be read by index (`{symbol.Name}[i]`) in the method that runs the query. Read the values you need and pass those on.");
        }

        // `buffer.Length`, the array's length, wherever it's read; any other member of the array refused. Null where the
        // member is of no buffer
        string BufferMember(MemberAccessExpressionSyntax m)
        {
            var symbol = model.GetSymbolInfo(m).Symbol;
            if (BufferOf(symbol) != null)
                return BufferUse(m, symbol);
            if (!(BufferOf(model.GetSymbolInfo(m.Expression).Symbol) is QueryBuffer buffer) || BufferSymbol(m.Expression, model) == null)
                return null;
            if (m.Name.Identifier.ValueText == "Length" && !IsWritten(m))
                return buffer.Refused != null ? "0" : buffer.Length.ToString(System.Globalization.CultureInfo.InvariantCulture);
            return RefuseAt(m, "PCS0533", $"`{m}` isn't supported on a query buffer in simulated code. Use `{buffer.Symbol.Name}[i]` or `{buffer.Symbol.Name}.Length`.");
        }

        // Whether a call that fills the buffer comes above `use` in the same method, and is made whatever happens
        // between: in a statement of the block the use is in or around it, or in the condition the use is under. `why`
        // says what's wrong where none does
        bool FilledAbove(SyntaxNode use, ISymbol symbol, out string why)
        {
            why = "no query fills it above this line";
            var body = Enclosing(use);
            if (body == null)
                return false;
            if (body is AnonymousFunctionExpressionSyntax || body is LocalFunctionStatementSyntax)
            {
                why = "this nested function can run at any time";
                return false;
            }
            bool under = false;
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (call.Span.End > use.SpanStart || Enclosing(call) != body || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol query) || !IsNonAllocQuery(query)
                    || !(ResultsOf(call, query)?.Expression is ExpressionSyntax results) || !Same(BufferSymbol(results, model), symbol))
                    continue;
                // The statement the call is made in, and the place that statement always runs in: its block, or itself
                // where it's an if's, a loop's or an else's one statement
                var statement = call.Ancestors().OfType<StatementSyntax>().First();
                SyntaxNode scope = statement.Parent is BlockSyntax || statement.Parent is SwitchSectionSyntax ? statement.Parent : statement;
                if (scope.Span.Contains(use.Span))
                    return true;
                under = true;
            }
            if (under)
                why = "the query above only runs sometimes";
            return false;
        }

        // The method, accessor or function a node is in
        static SyntaxNode Enclosing(SyntaxNode node) =>
            node.Ancestors().FirstOrDefault(a => a is BaseMethodDeclarationSyntax || a is AccessorDeclarationSyntax || a is AnonymousFunctionExpressionSyntax
                || a is LocalFunctionStatementSyntax || a is ArrowExpressionClauseSyntax && a.Parent is PropertyDeclarationSyntax);

        // Whether code under `body` reads one of the buffer (`buffer[i]`): where none does (the count alone is used),
        // there's no list, and the call drops what it found
        bool ElementRead(SyntaxNode body, ISymbol symbol) =>
            body != null && body.Under<ElementAccessExpressionSyntax>().Any(e => Same(BufferSymbol(e.Expression, model), symbol));

        // ---- What a method writes ----

        // The lists of the fields a method's NonAlloc queries fill, each the method's own, empty where it starts (a
        // local's is where it's declared: BufferLocal)
        void BufferPrelude(SyntaxNode body, int depth)
        {
            if (QueryBuffers().Count == 0)
                return;
            var declared = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol query) || !IsNonAllocQuery(query) || !(ResultsOf(call, query)?.Expression is ExpressionSyntax results)
                    || !(BufferSymbol(results, model) is IFieldSymbol field) || !(BufferOf(field) is QueryBuffer buffer) || buffer.Refused != null || !ElementRead(body, field) || !declared.Add(field))
                    continue;
                Line(depth, "mut List<" + BufferElement(buffer) + "> " + BufferName(buffer) + " = [];");
            }
        }

        // `Collider[] found = new Collider[8];`, a local a NonAlloc query fills: its list, empty. Null for any other
        string BufferLocal(VariableDeclaratorSyntax declarator)
        {
            if (!(model.GetDeclaredSymbol(declarator) is ILocalSymbol local) || !(BufferOf(local) is QueryBuffer buffer))
                return null;
            // One no line reads is written as nothing, and the call drops what it found (HeldBuffer)
            if (buffer.Refused == null && !ElementRead(Enclosing(declarator), local))
                return null;
            return "mut List<" + BufferElement(buffer) + "> " + BufferName(buffer) + " = []";
        }

        // A NonAlloc query's call: what the query found (its All form's, `found`), held to the array's length in the
        // method's own list, and how many
        string HeldBuffer(InvocationExpressionSyntax call, IMethodSymbol method, ArgumentSyntax results, string found)
        {
            // An array made where it's handed (`Physics.OverlapSphereNonAlloc(p, r, new Collider[1])`): nothing can read it,
            // so only the count is the code's, held to the array's length
            if (results != null && Strip(results.Expression) is ArrayCreationExpressionSyntax inline && MadeLength(inline, model) is int made)
                return UnityHeld() + "(" + found + ", " + made.ToString(System.Globalization.CultureInfo.InvariantCulture) + ", out _)";
            var symbol = results == null ? null : BufferSymbol(results.Expression, model);
            if (!(BufferOf(symbol) is QueryBuffer buffer))
            {
                string element = method.Name.StartsWith("Overlap", StringComparison.Ordinal) ? "Collider" : "RaycastHit";
                return RefuseAt(results ?? (SyntaxNode)call, "PCS0533", $"`Physics.{method.Name}` needs an array with a fixed length: `static readonly {element}[] found = new {element}[16];`.");
            }
            if (buffer.Refused != null)
                return RefuseAt(results, "PCS0533", buffer.Refused);
            return UnityHeld() + "(" + found + ", " + buffer.Length.ToString(System.Globalization.CultureInfo.InvariantCulture) + ", out " + (ElementRead(Enclosing(call), symbol) ? BufferName(buffer) : "_") + ")";
        }

        string UnityHeld() => Use("UnityHeld",
            "// What a NonAlloc query of Unity's leaves in the array the code handed it, which is the method's own list: the\n" +
            "// first `length` of what the query found (as long as the array is), and how many that is, which the call returns.\n" +
            "int UnityHeld<T>(List<T> found, int length, out List<T> held)\n" +
            "{\n" +
            "    held = found;\n" +
            "    if (held.count > length) held.Resize(length);\n" +
            "    return held.count;\n" +
            "}\n");
    }
}
