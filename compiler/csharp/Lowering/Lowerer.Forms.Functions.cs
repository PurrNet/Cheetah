// C#'s local functions. One is a function of the simulation's of its own, named after the method it is in
// (`Tick_Step` for `Step` in `Tick`), written after the code that reaches it; what it reads of the method's locals
// and parameters is handed to it first, `mut` where it changes them, and each call passes them on. One that reaches
// what only its method is handed (the entity, its components, the class's own fields, the clock a simulated class
// reads by name) is refused, with the method of the class's to make of it

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        sealed class LiftedFunction
        {
            public IMethodSymbol Symbol;
            public LocalFunctionStatementSyntax Syntax;
            public string Name, Space;
            public bool Refused;
            // What it reads of the code around it, in the order they are declared, with a name of each to read it by
            public readonly List<ISymbol> Captures = new List<ISymbol>();
            public readonly Dictionary<ISymbol, IdentifierNameSyntax> ReadAt = new Dictionary<ISymbol, IdentifierNameSyntax>(SymbolEqualityComparer.Default);
            public readonly HashSet<ISymbol> Changed = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            // The code it is in, as that was lowered
            public string Context;
            public bool LocalCode;
            public HashSet<ISymbol> MutableLocals;
            public Facts Outer;
            public bool Settled;
        }

        readonly Dictionary<IMethodSymbol, LiftedFunction> lifted = new Dictionary<IMethodSymbol, LiftedFunction>(SymbolEqualityComparer.Default);
        readonly HashSet<string> liftedNames = new HashSet<string>(StringComparer.Ordinal);
        // The one being written: a local function declared in it is of the same method
        LiftedFunction liftedNow;

        // The statement that declares one writes nothing where it is: the function is written once it is reached.
        void LocalFunctionStatement(LocalFunctionStatementSyntax lf)
        {
            if (model.GetDeclaredSymbol(lf) is IMethodSymbol local)
            {
                Lifted(local);
                Because("it's a function, which is written on its own");
            }
        }

        // A call of one: its captures first, then its own arguments.
        string LocalFunctionCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var f = Lifted(method.OriginalDefinition);
            if (f == null || f.Refused)
                return "default";
            var arguments = f.Captures.Select(CaptureArgument).ToList();
            arguments.AddRange(CallArguments(call, method));
            string typeArguments = call.Expression is GenericNameSyntax g ? TypeArguments(g, call) : "";
            return f.Name + typeArguments + "(" + string.Join(", ", arguments) + ")";
        }

        // One named as a value (`items.Sort(Compare)`, a Func): the function, where it reads nothing around it.
        string LocalFunctionValue(IdentifierNameSyntax id, IMethodSymbol method)
        {
            var f = Lifted(method.OriginalDefinition);
            if (f == null || f.Refused)
                return "default";
            if (f.Captures.Count > 0)
                return RefuseAt(id, "PCS0112", $"The local function `{id.Identifier.ValueText}` uses {Listed(f.Captures)} from the code around it, so it can't be passed as a value. Make {(f.Captures.Count == 1 ? "it a parameter" : "them parameters")}, or call it directly.");
            return f.Name;
        }

        string CaptureArgument(ISymbol captured)
        {
            var f = lifted.Values.First(l => l.ReadAt.ContainsKey(captured));
            return Identifier(f.ReadAt[captured]);
        }

        // The `by` of `Raise(by: 3)`: a parameter of what is called, and nothing this code reads
        static bool NamesArgument(SimpleNameSyntax id) => id.Parent is NameColonSyntax;

        static string Listed(IEnumerable<ISymbol> symbols) => string.Join(", ", symbols.Select(s => "`" + s.Name + "`"));

        // A local function's record: its name, what it reads around it, whether it can be one of the simulation's
        // (said where it can't, once). The first look at it (its call or its statement) makes the record, from the
        // code it is in.
        LiftedFunction Lifted(IMethodSymbol local)
        {
            if (local == null || local.MethodKind != MethodKind.LocalFunction)
                return null;
            if (lifted.TryGetValue(local, out var known))
                return known;
            if (!(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is LocalFunctionStatementSyntax syntax) || syntax.SyntaxTree != model.SyntaxTree)
                return null;
            var f = new LiftedFunction { Symbol = local, Syntax = syntax, Context = context, LocalCode = localCode, MutableLocals = mutableLocals, Outer = code ?? liftedNow?.Outer };
            lifted[local] = f;
            var member = syntax.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault();
            var owner = member == null ? null : model.GetDeclaredSymbol(member);
            f.Space = owner != null ? SpaceOf(owner) : space;
            // Its name: the method's, then each local function it is in, then its own
            var chain = syntax.AncestorsAndSelf().OfType<LocalFunctionStatementSyntax>().Reverse().Select(l => l.Identifier.ValueText);
            string wanted = (owner != null ? PurrName(owner is IMethodSymbol { MethodKind: MethodKind.Constructor } ctor ? ctor.ContainingType : owner) : "Local") + "_" + string.Join("_", chain);
            string name = wanted;
            for (int n = 2; liftedNames.Contains(f.Space + "/" + name) || compilation.GetSymbolsWithName(name, SymbolFilter.TypeAndMember).Any() || IsLanguages(name); n++)
                name = wanted + n;
            liftedNames.Add(f.Space + "/" + name);
            f.Name = name;
            f.Refused = LiftRefused(f);
            if (!f.Refused)
                Reach(local);
            return f;
        }

        // Says why a local function can't be one of the simulation's, once; false where it can.
        bool LiftRefused(LiftedFunction f)
        {
            var lf = f.Syntax;
            var local = f.Symbol;
            string name = lf.Identifier.ValueText;
            bool Said(SyntaxNodeOrToken at, string message)
            {
                refusing = true;
                Report(at.GetLocation(), "PCS0112", message);
                refusing = false;
                return true;
            }
            bool Refuse(SyntaxNodeOrToken at, string why) =>
                Said(at, $"The local function `{name}` can't {why}. Make it a method of the class and pass in what it needs.");
            if (local.IsAsync || lf.DescendantNodes().Any(n => n is YieldStatementSyntax && n.Ancestors().OfType<LocalFunctionStatementSyntax>().First() == lf))
                return Said(lf.Identifier, $"The local function `{name}` can't {(local.IsAsync ? "be `async`" : "use `yield`")}. Make it a method of the class.");
            if (local.ContainingSymbol is IMethodSymbol around && around.TypeParameters.Length > 0
                && lf.DescendantNodesAndSelf().OfType<TypeSyntax>().Any(t => model.GetTypeInfo(t).Type is ITypeParameterSymbol tp && around.TypeParameters.Contains(tp, SymbolEqualityComparer.Default)))
                return Said(lf.Identifier, $"The local function `{name}` can't use the type parameters of the method around it. Make it a generic method of the class.");
            foreach (var node in lf.DescendantNodes())
            {
                switch (node)
                {
                    case BlockSyntax sent when sent.Statements.Count > 0 && IsSent(sent): // (`SendMessage("Heal", 2)`, read as its calls: Identity.Sent)
                        return Refuse(sent, "send messages");
                    case ThisExpressionSyntax _:
                    case BaseExpressionSyntax _:
                        return Refuse(node, "use `this`");
                    case SimpleNameSyntax id when model.GetSymbolInfo(id).Symbol is ISymbol symbol && !symbol.IsStatic
                        && (symbol is IFieldSymbol || symbol is IPropertySymbol || symbol is IMethodSymbol { MethodKind: MethodKind.Ordinary } || symbol is IEventSymbol)
                        && !(id.Parent is MemberAccessExpressionSyntax access && access.Name == id) && !(id.Parent is MemberBindingExpressionSyntax)
                        && !(id.Parent is AssignmentExpressionSyntax set && set.Left == id && set.Parent is InitializerExpressionSyntax):
                        return Refuse(id, $"use the class member `{id.Identifier.ValueText}`");
                    case MemberAccessExpressionSyntax m when model.GetTypeInfo(m.Expression).Type is INamedTypeSymbol type && IsIdentity(type):
                        return Refuse(m, $"use the entity `{m.Expression}`");
                    case MemberAccessExpressionSyntax m when model.GetSymbolInfo(m).Symbol is ISymbol clock && (IsMatchClock(clock) || IsUnityTime(clock.ContainingType)) && f.Outer?.Identity != null:
                        return Refuse(m, "read the match time");
                    case IdentifierNameSyntax id when model.GetSymbolInfo(id).Symbol is ISymbol clock && (IsMatchClock(clock) || IsUnityTime(clock.ContainingType)) && f.Outer?.Identity != null:
                        return Refuse(id, "read the match time");
                    case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol callee:
                    {
                        if (ApiOf(callee) != Api.None || IsMaking(callee))
                            return Refuse(call, $"call `{callee.Name}`, which needs the current entity");
                        var original = (callee.ReducedFrom ?? callee).OriginalDefinition;
                        if (original.MethodKind == MethodKind.Ordinary && original.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(original) && Known(original) is Facts called && called.Hidden)
                            return Refuse(call, $"call `{callee.Name}`, which needs the current entity or the match time");
                        // ...or that takes the entity of an object, where a local function is handed the component alone
                        if (call.ArgumentList.Arguments.FirstOrDefault(a => IsReferenceParameter(ParameterOf(a, callee)) && HandedComponent(a.Expression)) is ArgumentSyntax taken)
                            return Refuse(taken, $"use the entity `{taken.Expression}`");
                        break;
                    }
                    case StatementSyntax s when f.Outer != null && f.Outer.Out.ContainsKey(s):
                        return Refuse(s, "contain a View or raise an event");
                }
            }
            // What it reads of the code around it, and what it hands on to the local functions it calls
            var direct = new Dictionary<IMethodSymbol, List<ISymbol>>(SymbolEqualityComparer.Default);
            var family = new List<IMethodSymbol> { local };
            for (int i = 0; i < family.Count; i++)
            {
                var one = family[i];
                var oneSyntax = (LocalFunctionStatementSyntax)one.DeclaringSyntaxReferences[0].GetSyntax();
                var reads = new List<ISymbol>();
                foreach (var id in oneSyntax.Under<IdentifierNameSyntax>())
                {
                    var symbol = model.GetSymbolInfo(id).Symbol;
                    if (symbol is IMethodSymbol callee && callee.MethodKind == MethodKind.LocalFunction)
                    {
                        if (!family.Contains(callee.OriginalDefinition, SymbolEqualityComparer.Default))
                            family.Add((IMethodSymbol)callee.OriginalDefinition);
                        continue;
                    }
                    if (!(symbol is ILocalSymbol || symbol is IParameterSymbol) || NamesArgument(id) || Inside(symbol, oneSyntax))
                        continue;
                    if (!f.ReadAt.ContainsKey(symbol))
                        f.ReadAt[symbol] = id;
                    if (!reads.Contains(symbol, SymbolEqualityComparer.Default))
                        reads.Add(symbol);
                }
                direct[one] = reads;
            }
            // Those around `local` itself: what the family reads that is declared outside it
            var captures = direct.Values.SelectMany(r => r).Where(s => !Inside(s, lf)).Distinct(SymbolEqualityComparer.Default)
                .OrderBy(s => s.Locations.FirstOrDefault()?.SourceSpan.Start ?? 0).ToList();
            foreach (var captured in captures)
            {
                var type = (captured as ILocalSymbol)?.Type ?? ((IParameterSymbol)captured).Type;
                var at = f.ReadAt[captured];
                if (IsIdentity(type))
                    return Refuse(at, $"use the entity `{captured.Name}`");
                if (f.Outer != null && captured is ILocalSymbol aliased && (f.Outer.Aliases.ContainsKey(aliased) || f.Outer.TransformAliases.Contains(aliased) || f.Outer.Lookups.ContainsKey(aliased)))
                    return Refuse(at, $"use the component `{captured.Name}`");
                f.Captures.Add(captured);
            }
            // ...and those it changes: written, changed by a call, handed on by `ref`, or changed by a local function
            // it calls
            foreach (var captured in f.Captures)
                if (CaptureChanged(f, captured))
                    f.Changed.Add(captured);
            return false;
        }

        // Whether `e` is an object a local function is handed, by any name: `its`, `(Unit)its`, `one` after `var one = its`
        bool HandedComponent(ExpressionSyntax e) => Strip(e) switch
        {
            CastExpressionSyntax cast => HandedComponent(cast.Expression),
            ConditionalExpressionSyntax either => HandedComponent(either.WhenTrue) || HandedComponent(either.WhenFalse),
            IdentifierNameSyntax id => model.GetSymbolInfo(id).Symbol switch
            {
                IParameterSymbol its => IsIdentity(its.Type) && !IsReferenceParameter(its),
                ILocalSymbol one => one.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: { Value: ExpressionSyntax value } } && HandedComponent(value),
                _ => false,
            },
            _ => false,
        };

        static bool Inside(ISymbol symbol, SyntaxNode node) =>
            symbol.DeclaringSyntaxReferences.Any(r => r.SyntaxTree == node.SyntaxTree && node.Span.Contains(r.Span));

        bool CaptureChanged(LiftedFunction f, ISymbol captured)
        {
            var lf = f.Syntax;
            if (captured is IParameterSymbol p)
            {
                // The World the method is handed is handed on as the method has it: `mut` where it writes through it
                if (IsPurr(p.Type, "World"))
                    return f.Outer != null && f.Outer.World == Access.Write && Same(p, f.Outer.WorldParameter);
                return MayWrite(lf, p);
            }
            foreach (var target in Writes(lf))
                if (Same(model.GetSymbolInfo(Root(target)).Symbol, captured))
                    return true;
            foreach (var call in lf.Under<InvocationExpressionSyntax>())
                if (call.Expression is MemberAccessExpressionSyntax access && model.GetSymbolInfo(call).Symbol is IMethodSymbol m && Changes(m, access.Expression)
                    && Same(model.GetSymbolInfo(Root(access.Expression)).Symbol, captured))
                    return true;
            return false;
        }

        // Writes a local function the code reached, as a function of its own.
        void LocalFunction(LocalFunctionStatementSyntax lf, IMethodSymbol local)
        {
            if (!lifted.TryGetValue(local, out var f) || f.Refused || f.Settled)
                return;
            f.Settled = true;
            var saved = (context, localCode, entityParameter, mutableLocals, borrows, asyncWritten, code, liftedNow);
            try
            {
                liftedNow = f;
                context = f.Context;
                localCode = f.LocalCode;
                entityParameter = null;
                mutableLocals = f.MutableLocals ?? new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                borrows = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
                asyncWritten = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                code = null;
                From(lf);
                Into(f.Space, f.Symbol);
                if (output.Length > 0)
                    output.Append('\n');
                Line(0, LiftedSignature(f));
                Line(0, "{");
                if (lf.ExpressionBody != null)
                    ExpressionBody(lf.ExpressionBody.Expression, !local.ReturnsVoid, 1);
                else if (lf.Body != null)
                    WholeBody(lf.Body, 1, () => Statements(lf.Body.Statements, 1));
                Line(0, "}");
            }
            finally
            {
                (context, localCode, entityParameter, mutableLocals, borrows, asyncWritten, code, liftedNow) = saved;
            }
        }

        // `Type Name<T>(captures, own parameters)[ fails E][ where ...]`
        string LiftedSignature(LiftedFunction f)
        {
            var local = f.Symbol;
            var at = f.Syntax;
            var text = new StringBuilder();
            var returns = local.ReturnType;
            string fails = null;
            if (IsResult(returns, out var value, out var error))
            {
                fails = TypeName(error, at);
                returns = value;
            }
            text.Append(returns == null || local.ReturnsVoid ? "void" : TypeOf(local, returns, at)).Append(' ').Append(f.Name).Append(TypeParameters(local.TypeParameters, at));
            var parameters = new List<string>();
            foreach (var captured in f.Captures)
            {
                var type = (captured as ILocalSymbol)?.Type ?? ((IParameterSymbol)captured).Type;
                if (captured is IParameterSymbol p && type is INamedTypeSymbol query && IsPurr(query, "Query") && query.TypeArguments.Length == 1)
                {
                    parameters.Add(Query(query.TypeArguments[0], p.Name, at, RowFieldsWritten(f.Syntax, p), p));
                    continue;
                }
                string typeName = IsPurr(type, "Entity") || IsPurr(type, "LocalEntity") ? TypeName(type, at) : TypeOf(captured, type, at);
                parameters.Add((f.Changed.Contains(captured) ? "mut " : "") + typeName + " " + captured.Name);
            }
            string own = Parameters(local.Parameters, at);
            if (own.Length > 0)
                parameters.Add(own);
            text.Append('(').Append(string.Join(", ", parameters)).Append(')');
            if (fails != null)
                text.Append(" fails ").Append(fails);
            text.Append(Constraints(local.TypeParameters, at));
            return text.ToString();
        }

        // The row fields a method or local function writes through a query it is handed (`foreach (ref var f in rows)`,
        // `foreach (ref var f in rows.Parallel())`, or `Parallel.ForEach(rows, (ref Row f) => ...)`).
        HashSet<string> RowFieldsWritten(SyntaxNode body, IParameterSymbol query)
        {
            var written = new HashSet<string>(StringComparer.Ordinal);
            foreach (var loop in body.Under<ForEachStatementSyntax>())
            {
                bool parallel = false;
                var source = loop.Expression;
                while (source is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax access)
                {
                    if (access.Name.Identifier.ValueText == "Parallel" && model.GetSymbolInfo(call).Symbol is IMethodSymbol pm && IsPurrApi(pm))
                        parallel = true;
                    source = access.Expression;
                }
                if (!(source is IdentifierNameSyntax id) || !Same(model.GetSymbolInfo(id).Symbol, query))
                    continue;
                CollectRowWrites(model.GetDeclaredSymbol(loop), loop.Identifier.ValueText, loop.Statement, parallel, written);
            }
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol m) || !IsPurr(m.ContainingType, "Parallel") || m.Name != "ForEach" || call.ArgumentList.Arguments.Count < 2)
                    continue;
                var source = call.ArgumentList.Arguments[0].Expression;
                while (source is InvocationExpressionSyntax inner && inner.Expression is MemberAccessExpressionSyntax access)
                    source = access.Expression;
                if (!(source is IdentifierNameSyntax id) || !Same(model.GetSymbolInfo(id).Symbol, query))
                    continue;
                var lambda = call.ArgumentList.Arguments.Select(a => a.Expression).OfType<LambdaExpressionSyntax>().FirstOrDefault();
                var param = lambda is SimpleLambdaExpressionSyntax simple ? simple.Parameter
                    : (lambda as ParenthesizedLambdaExpressionSyntax)?.ParameterList.Parameters.FirstOrDefault();
                if (param == null)
                    continue;
                CollectRowWrites(model.GetDeclaredSymbol(param), param.Identifier.ValueText, lambda.Body, parallel: true, written);
            }
            return written;
        }

        void CollectRowWrites(ISymbol row, string rowName, SyntaxNode body, bool parallel, HashSet<string> written)
        {
            if (row == null)
                return;
            foreach (var target in Writes(body))
            {
                // f.fighter.flash: the binding is the member right after the loop's variable
                ExpressionSyntax e = target, below = null;
                while (e is MemberAccessExpressionSyntax m)
                {
                    below = e;
                    e = m.Expression;
                }
                if (e is IdentifierNameSyntax variable && Same(model.GetSymbolInfo(variable).Symbol, row) && below is MemberAccessExpressionSyntax binding)
                {
                    if (!localCode)
                    {
                        string compType = model.GetTypeInfo(binding).Type?.Name ?? binding.Name.Identifier.ValueText;
                        Report(target, "PCS0525", parallel
                            ? $"`{target}` can't be changed, because query rows are read-only in a parallel loop. Move the change to a `[Simulate]` method that takes `ref {compType}`."
                            : $"`{target}` can't be changed, because query rows are read-only. Use `world.Edit({rowName}.entity, (ref {compType} changed) => {{ ... }})`, or a `[Simulate]` method that takes `ref {compType}`.");
                        continue;
                    }
                    written.Add(binding.Name.Identifier.ValueText);
                }
            }
        }
    }
}
