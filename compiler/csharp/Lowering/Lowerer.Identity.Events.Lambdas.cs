// A lambda handed to an event the simulation's code subscribes to (`player.Died += c => SetPhase(Phase.Defeat);`,
// `onDeath.AddListener(() => Count(3))`): a method of its class's, which the raise calls as it calls a method
// subscribed, for the object whose code subscribed it. Its code is studied as a method's (Identity.Facts, `Learn`, its
// `Accessor`), and is no code of the method it is written in, which runs none of it (`lambdasApart`). It is written as a
// function of its own, named after that method (`TurnManager_Start_heard1`).
//
// What it takes with it of the code around it (a local, a parameter) is taken by value when it is subscribed, kept in
// the subscription beside its entity: the event's list is then of a struct of its own (`PurrHeard_Wave_Cleared`), with a
// field for each. That is C#'s meaning where nothing changes the local after the lambda takes it, which is the rule:
// one that is changed after (later in the method, in a loop around the lambda, or by a lambda or a local function) is
// refused with the line to write.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        sealed class HeardLambda
        {
            public IMethodSymbol Symbol;
            public AnonymousFunctionExpressionSyntax Syntax;
            public Subscribers Subscribers;
            public string Name;                         // Its function
            public IMethodSymbol Around;                // The method it is written in
            // What it takes with it of the code around it, in the order it first names them
            public readonly List<ISymbol> Captures = new List<ISymbol>();
            public string Refused;                      // Why what it takes can't be kept, with what to write
        }

        readonly Dictionary<IMethodSymbol, HeardLambda> heardLambdas = new Dictionary<IMethodSymbol, HeardLambda>(SymbolEqualityComparer.Default);
        // Every lambda handed to such an event (by `+=`, `-=`, AddListener, RemoveListener): no code of its method's
        readonly HashSet<SyntaxNode> lambdasApart = new HashSet<SyntaxNode>();
        readonly Dictionary<string, int> lambdaCounts = new Dictionary<string, int>(StringComparer.Ordinal);

        // Read from the text, before the study (Events): its name, and what it takes with it
        void LambdaHeard(IMethodSymbol lambda, AnonymousFunctionExpressionSyntax syntax, Subscribers h, CachedModel m)
        {
            if (heardLambdas.ContainsKey(lambda))
                return;
            var around = AroundOf(lambda);
            string stem = lambda.ContainingType.Name + "_" + (around?.MethodKind == MethodKind.Constructor ? "new" : around?.Name ?? "code");
            lambdaCounts.TryGetValue(stem, out var n);
            lambdaCounts[stem] = ++n;
            var l = new HeardLambda { Symbol = lambda, Syntax = syntax, Subscribers = h, Around = around, Name = stem + "_heard" + n.ToString(CultureInfo.InvariantCulture) };
            heardLambdas[lambda] = l;
            foreach (var id in syntax.Body.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
            {
                var symbol = m.GetSymbolInfo(id).Symbol;
                if (!(symbol is ILocalSymbol || symbol is IParameterSymbol) || NamesArgument(id) || l.Captures.Contains(symbol, SymbolEqualityComparer.Default))
                    continue;
                // Its own (a parameter, a local it declares) is no capture
                var declared = symbol.DeclaringSyntaxReferences.FirstOrDefault();
                if (declared == null || declared.SyntaxTree == syntax.SyntaxTree && syntax.Span.Contains(declared.Span))
                    continue;
                l.Captures.Add(symbol);
            }
            l.Refused = CaptureRefused(l, m);
            // What it takes is kept in each subscription: the event's list is of a struct of its own
            if (l.Captures.Count > 0 && l.Refused == null)
                h.Struct = "PurrHeard_" + (h.Stem ?? h.Owner.Name + "_" + h.Event.Name);
        }

        // The method a lambda is written in, through the lambdas and local functions around it
        static IMethodSymbol AroundOf(IMethodSymbol lambda)
        {
            ISymbol around = lambda.ContainingSymbol;
            while (around is IMethodSymbol inner && (inner.MethodKind == MethodKind.AnonymousFunction || inner.MethodKind == MethodKind.LocalFunction))
                around = inner.ContainingSymbol;
            return around as IMethodSymbol;
        }

        // Why what a lambda takes with it can't be kept by value, with the line to write; null where it can. A local is
        // taken as it is when the lambda is subscribed, which is C#'s meaning where nothing changes it after: no
        // write of it later in the method, in a loop around the lambda (each turn of it changes it again), or in a
        // lambda or a local function (which may run any time). Its type must be one a component can hold. (C# itself
        // refuses a lambda that takes a `ref` local or a `ref`, `in` or `out` parameter, CS8175 and CS1628.)
        string CaptureRefused(HeardLambda l, CachedModel m)
        {
            foreach (var captured in l.Captures)
            {
                var type = captured is ILocalSymbol local ? local.Type : ((IParameterSymbol)captured).Type;
                // (An object or a list, where two names can be one: the lambda has that one, whatever is changed in it)
                bool shares = IsCapturedObject(captured);
                if (!CanKeep(type) && !shares)
                    return $"The lambda `{LambdaText(l.Syntax)}` can't capture `{captured.Name}` (`{type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}`). Read it from a field of `{l.Symbol.ContainingType.Name}`, or capture a simple value, like a number, an enum or a simulated object.";
                var body = captured.ContainingSymbol.DeclaringSyntaxReferences.Select(x => x.GetSyntax()).FirstOrDefault(x => x.SyntaxTree == l.Syntax.SyntaxTree && x.Span.Contains(l.Syntax.Span));
                if (body == null)
                    continue;
                var saved = model;
                model = m;
                var writes = Writes(body).Where(t => Same(m.GetSymbolInfo(shares ? Strip(t) : Root(t)).Symbol, captured)).ToList();
                model = saved;
                foreach (var w in writes)
                {
                    var line = w.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
                    string where = $"line {line.ToString(CultureInfo.InvariantCulture)}";
                    bool after = w.SpanStart >= l.Syntax.SpanStart;
                    bool looped = l.Syntax.Ancestors().TakeWhile(a => a != body).Any(a => (IsLoop(a) || a is ForEachVariableStatementSyntax) && a.Span.Contains(w.Span));
                    bool later = w.Ancestors().TakeWhile(a => a != body).Any(a => a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax);
                    if (!after && !looped && !later)
                        continue;
                    string how = looped ? "changed by the loop around the lambda" : later ? "changed by a lambda or a local function" : "changed after the lambda takes it";
                    return $"The lambda `{LambdaText(l.Syntax)}` captures `{captured.Name}`, which is {how} ({where}). Capture a copy (`var {captured.Name}Now = {captured.Name};`), or keep it in a field of `{l.Symbol.ContainingType.Name}`.";
                }
            }
            return null;
        }

        // The objects the lambda whose function is next takes with it: locals of that function (Body)
        List<ISymbol> objectsTaken = new List<ISymbol>();

        bool IsCapturedObject(ISymbol captured) => SayCopies && (captured is ILocalSymbol local ? local.Type : ((IParameterSymbol)captured).Type) is var type && (IsDataClass(type) || IsShared(type));

        // A value a component can hold: a number, a bool, an enum, a struct (Unity's vectors, the game's own), text,
        // a simulated object (its entity)
        static bool CanKeep(ITypeSymbol type) =>
            type.IsValueType && !type.IsRefLikeType || type.SpecialType == SpecialType.System_String || IsIdentity(type) || IsEntityObject(type);

        // A lambda's text, short, for a message
        static string LambdaText(AnonymousFunctionExpressionSyntax lambda) => OneLine(lambda.ToString(), 48);

        // Code on one line, cut to `max` characters, for a message
        static string OneLine(string code, int max)
        {
            string text = string.Join(" ", WithoutNotes(code).Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries).Select(x => x.Trim()));
            return text.Length <= max ? text : text.Substring(0, max - 3) + "...";
        }

        // The study's (Identity.Facts, `Learn`): the code of a lambda subscribed to such an event, a method's as a
        // property's `get` is. Null for any other method.
        SyntaxNode HeardLambdaCode(IMethodSymbol method) =>
            method.MethodKind == MethodKind.AnonymousFunction && heardLambdas.TryGetValue(method, out var l) ? l.Syntax : null;

        // Whether a node is inside such a lambda in `f`'s code, where it isn't `f`'s own: the study of the method it is
        // written in reads none of it (Identity.Shown, `Seen`, `Writes`)
        bool InLambdaApart(Facts f, SyntaxNode node)
        {
            if (lambdasApart.Count == 0)
                return false;
            for (var at = node; at != null && at != f.Code; at = at.Parent)
                if (lambdasApart.Contains(at))
                    return true;
            return false;
        }

        // A node of `f`'s code, not one of a lambda apart from it
        bool ApartFrom(Facts f, SyntaxNode n) => n is AttributeListSyntax || n != f.Code && lambdasApart.Contains(n);

        IEnumerable<SyntaxNode> CodeNodes(Facts f) =>
            f.Code.DescendantNodes(n => !ApartFrom(f, n)).Where(n => !ApartFrom(f, n));

        // The function a case is: a method's Purr name, or a lambda's
        string CaseFunction(IMethodSymbol c) => heardLambdas.TryGetValue(c, out var l) ? l.Name : PurrName(c);

        // A case as a message names it, between backticks: `Class.Method`, or the lambda's text
        string CaseName(IMethodSymbol c) => heardLambdas.TryGetValue(c, out var l) ? LambdaText(l.Syntax) : c.ContainingType.Name + "." + c.Name;

        // A method a thread's message names as called: `Hit`, or the lambda `left => ...` a raise calls
        string CalledSaid(IMethodSymbol method) =>
            heardLambdas.TryGetValue(method, out var l) ? $"the lambda `{LambdaText(l.Syntax)}`" : $"`{method.Name}`";

        // ...as a method's Said is (Identity.Properties, `NameSaid`)
        static string LambdaSaid(IMethodSymbol method) =>
            method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is AnonymousFunctionExpressionSyntax lambda ? LambdaText(lambda) : "lambda";

        // The type a value it takes is kept as: a simulated object's entity, else as a field of its type is
        string CaptureType(ISymbol captured, SyntaxNode at)
        {
            var type = captured is ILocalSymbol local ? local.Type : ((IParameterSymbol)captured).Type;
            return type is INamedTypeSymbol named && IsIdentity(named) ? SelfOf(named) : TypeName(type, at);
        }

        // The field of the subscription that keeps what case `which` takes with it
        static string CaptureField(ISymbol captured, int which) => captured.Name + which.ToString(CultureInfo.InvariantCulture);

        // `struct PurrHeard_Wave_Cleared { Entity who; int which; int amount2; }`: an event's subscriptions where a lambda
        // subscribed to it takes values with it
        void HeardStructDeclared(Subscribers h)
        {
            if (h.Struct == null || helpers.ContainsKey("struct " + h.Struct))
                return;
            var at = h.Event.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            var lines = new List<string> { h.Single ? $"// Code kept in `{PlaceSaid(h)}` by the simulation's code: the entity it runs for, which method it is (0 for none), and what a lambda takes with it"
                : h.Inspector.Count > 0 ? $"// A method subscribed to `{h.Owner.Name}.{h.Event.Name}` by the simulation's code or wired to it in the Inspector: the entity it runs for, which method it is, and what a lambda subscribed or the Inspector's argument takes with it"
                : $"// A method subscribed to `{h.Owner.Name}.{h.Event.Name}` by the simulation's code: the entity it runs for, which method it is, and what a lambda subscribed takes with it", "struct " + h.Struct, "{", "    Entity who;", "    int which;" };
            for (int i = 0; i < h.Cases.Count; i++)
                if (heardLambdas.TryGetValue(h.Cases[i], out var l) && l.Refused == null)
                    foreach (var captured in l.Captures)
                        lines.Add("    " + CaptureType(captured, at) + " " + CaptureField(captured, i + 1) + ";");
            lines.AddRange(InspectorKeptFields(h, at)); // ...and the values the Inspector keeps for its listeners (Events.Inspector)
            lines.Add("}");
            helpers["struct " + h.Struct] = string.Join("\n", lines) + "\n";
        }

        // What a subscription of a lambda that takes values hands its event's `_subscribe`: the struct, made where the
        // lambda is, of the values as they are there
        string KeptSubscription(Subscribers h, IMethodSymbol target, string who, int which)
        {
            var parts = new List<string> { "who = " + who, "which = " + which.ToString(CultureInfo.InvariantCulture) };
            if (heardLambdas.TryGetValue(target, out var l))
                foreach (var captured in l.Captures)
                {
                    var named = l.Syntax.Body.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().First(id => Same(model.GetSymbolInfo(id).Symbol, captured));
                    var type = captured is ILocalSymbol local ? local.Type : ((IParameterSymbol)captured).Type;
                    parts.Add(CaptureField(captured, which) + " = " + (type is INamedTypeSymbol identity && IsIdentity(identity) ? EntityText(named) : Expression(named)));
                }
            return h.Struct + " { " + string.Join(", ", parts) + " }";
        }

        // ...and what the raise hands the lambda of them
        IEnumerable<string> CapturesHanded(IMethodSymbol c, int which) =>
            heardLambdas.TryGetValue(c, out var l) ? l.Captures.Select(x => "heard." + CaptureField(x, which)) : Enumerable.Empty<string>();

        // `void TurnManager_Start_heard1(mut TurnManager turnManager, Entity<Combatant> c)`: the lambda's function, once a
        // raise or a subscription reaches it (Lowerer, `WriteReached`)
        void HeardLambdaFunction(IMethodSymbol lambda, SyntaxNode syntax)
        {
            if (!heardLambdas.TryGetValue(lambda, out var l) || l.Refused != null)
                return;
            model = ModelOf(syntax.SyntaxTree);
            Begin(syntax, "function");
            Unview();
            code = Known(lambda);
            if (code == null)
                return;
            Viewed(code);
            lowered.Add(lambda);
            From(syntax);
            Into(SpaceOf(lambda.ContainingType), lambda.ContainingType);
            names[space + "/" + l.Name] = lambda;
            if (output.Length > 0)
                output.Append('\n');
            var head = new List<string>();
            foreach (var captured in l.Captures)
                head.Add(CaptureType(captured, syntax) + " " + captured.Name + (IsCapturedObject(captured) ? "Taken" : ""));
            for (int i = 0; i < lambda.Parameters.Length; i++)
            {
                var p = lambda.Parameters[i];
                string text = Parameters(new[] { p }, syntax);
                // A parameter it names `_` is one it doesn't use
                if (p.Name == "_" && text.EndsWith(" _", StringComparison.Ordinal))
                    text = text.Substring(0, text.Length - 1) + "unused" + i.ToString(CultureInfo.InvariantCulture);
                head.Add(text);
            }
            var h = l.Subscribers;
            Line(0, h.Single ? $"// The lambda `{LambdaText(l.Syntax)}` in `{lambda.ContainingType.Name}.{l.Around?.Name}`, kept in `{PlaceSaid(h)}`: a method of its class's, which a call of it runs"
                : $"// The lambda `{LambdaText(l.Syntax)}` in `{lambda.ContainingType.Name}.{l.Around?.Name}`, subscribed to `{h.Owner.Name}.{h.Event.Name}`: a method of its class's, which a raise calls");
            Line(0, (lambda.ReturnsVoid ? "void" : TypeName(lambda.ReturnType, syntax)) + " " + l.Name + "(" + string.Join(", ", head) + ")" + Given(HiddenParameters(code)));
            // (An object it takes is the one the code around it has, which its code can change)
            objectsTaken = l.Captures.Where(IsCapturedObject).ToList();
            Body(syntax, 0);
        }
    }
}
