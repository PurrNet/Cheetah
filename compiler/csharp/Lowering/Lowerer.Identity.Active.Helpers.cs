// A method of the game's that turns a simulated object on or off, as the code that calls it is told of it.
// `SetActive` in a method is the simulation's where the simulation runs the method. Where it can't, what is said at the
// call is about the turn: a View that calls it would turn Unity's object on this machine and leave the match's as it
// was, with nothing said (UnityChange); and a call of one that is plain C# (it asks something only Unity has) was told
// to be written in a View, which is that same mistake (TurnedApart).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Where a call turns a simulated object: the `SetActive` or the set of `enabled`, the method it is in, and for a
        // parameter it turns, the parameter and the simulated class it was handed, where that is seen.
        sealed class TurnFound
        {
            public ExpressionSyntax At;
            // ...as it is written: the whole of `obj?.SetActive(false)`
            public string Written => Brief((SyntaxNode)At.Ancestors().OfType<ConditionalAccessExpressionSyntax>().FirstOrDefault(maybe => maybe.WhenNotNull == At) ?? At);
            public CachedModel Model;
            public IMethodSymbol In;
            public IParameterSymbol Of;
            public INamedTypeSymbol Class;
        }

        // By the method and which of its parameters it is handed simulated objects for. Null while one is worked out: a
        // method that calls itself turns what its other lines do
        readonly Dictionary<string, TurnFound> turnsBelow = new Dictionary<string, TurnFound>();

        static readonly Dictionary<IParameterSymbol, INamedTypeSymbol> NoneTurned = new Dictionary<IParameterSymbol, INamedTypeSymbol>(SymbolEqualityComparer.Default);

        TurnFound TurnBelow(InvocationExpressionSyntax call, CachedModel m) => TurnBelow(call, m, NoneTurned);

        // ...with `supposed`, one of its arguments, taken for a simulated object whatever it is
        TurnFound TurnBelow(InvocationExpressionSyntax call, CachedModel m, Dictionary<IParameterSymbol, INamedTypeSymbol> above, ExpressionSyntax supposed = null)
        {
            if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol called))
                return null;
            var method = (called.ReducedFrom ?? called).OriginalDefinition;
            // A [Command] a View calls is sent to the server, which runs it in the simulation; which body a virtual
            // method's call runs isn't known
            if (method.MethodKind != MethodKind.Ordinary || method.IsVirtual || method.IsOverride || method.IsAbstract || method.DeclaringSyntaxReferences.Length == 0
                || IsGenerated(method) || IsCalledView(method) || Entries.Any(k => Has(method, k)))
                return null;
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            if (syntax == null)
                return null;
            var handed = new Dictionary<IParameterSymbol, INamedTypeSymbol>(SymbolEqualityComparer.Default);
            foreach (var parameter in method.Parameters)
                if (HandedValue(call, called, parameter) is ExpressionSyntax given)
                    if (given == supposed)
                        handed[parameter] = null;
                    else if (TurnedObject(given, m, above, out _, out var type))
                        handed[parameter] = type;
            string key = method.ToDisplayString() + "@" + syntax.SyntaxTree.FilePath + ":" + syntax.SpanStart
                + string.Concat(method.Parameters.Where(handed.ContainsKey).Select(p => "," + p.Ordinal + "=" + handed[p]?.ToDisplayString()));
            if (turnsBelow.TryGetValue(key, out var known))
                return known;
            turnsBelow[key] = null;
            var model = ModelOf(syntax.SyntaxTree);
            // (What a lambda in it does is done when something calls it)
            foreach (var node in ((SyntaxNode)syntax.Body ?? syntax.ExpressionBody).DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax)))
            {
                ExpressionSyntax of = null;
                if (node is AssignmentExpressionSyntax set && IsEnabledMember(model.GetSymbolInfo(Strip(set.Left)).Symbol))
                    of = Strip(set.Left);
                else if (node is InvocationExpressionSyntax turn && model.GetSymbolInfo(turn).Symbol is IMethodSymbol asked)
                {
                    if (asked.Name == "SetActive" && IsActiveMember(asked))
                        of = ReceiverOf(turn);
                    else if (TurnBelow(turn, model, handed) is TurnFound below)
                        return turnsBelow[key] = below;
                }
                if (of == null)
                    continue;
                IParameterSymbol parameter = null;
                INamedTypeSymbol type = null;
                if (node is AssignmentExpressionSyntax ? EnabledOf(of, model) != null || TurnedObject(ReceiverOf(of), model, handed, out parameter, out type)
                    : TurnedObject(of, model, handed, out parameter, out type))
                    return turnsBelow[key] = new TurnFound { At = (ExpressionSyntax)node, Model = model, In = method, Of = parameter, Class = type };
            }
            return null;
        }

        // Whether a value is a simulated object, or one of its parts: a simulated class, its `gameObject` or `transform`,
        // a parameter the call handed one for, or a local made from any of these.
        bool TurnedObject(ExpressionSyntax e, CachedModel m, Dictionary<IParameterSymbol, INamedTypeSymbol> handed, out IParameterSymbol parameter, out INamedTypeSymbol type)
        {
            parameter = null;
            type = null;
            for (e = e == null ? null : Strip(e); e != null;)
            {
                if (m.GetTypeInfo(e).Type is INamedTypeSymbol named && IsIdentity(named))
                {
                    type = named;
                    parameter = m.GetSymbolInfo(e).Symbol as IParameterSymbol;
                    return true;
                }
                var symbol = m.GetSymbolInfo(e).Symbol;
                if (symbol is IParameterSymbol given)
                {
                    parameter = given;
                    return handed.TryGetValue(given, out type);
                }
                if (symbol is ILocalSymbol local)
                {
                    var made = (local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() as VariableDeclaratorSyntax)?.Initializer?.Value;
                    e = made == null || made.Span.Contains(e.Span) ? null : Strip(made);
                    continue;
                }
                if (symbol is IPropertySymbol part && (part.Name == "gameObject" || part.Name == "transform") && IsUnity(part.ContainingType) && ReceiverOf(e) is ExpressionSyntax of)
                {
                    e = Strip(of);
                    continue;
                }
                return SimulatedObject(e, m);
            }
            return false;
        }

        // What is said of a line of simulated code that is plain C# for calling a method that turns a simulated object:
        // what keeps the method out of the simulation, as no View turns the match's object. Null for any other line.
        string TurnedApart(SyntaxNode line, CachedModel m, out SyntaxNode at)
        {
            at = null;
            foreach (var call in line.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
            {
                if (!(TurnBelow(call, m) is TurnFound turned))
                    continue;
                at = call;
                string method = turned.In.Name;
                string said = $"`{Brief(call)}` turns a simulated object on or off (`{turned.Written}`), but `{method}` isn't simulated code";
                if (!turned.In.IsStatic && !IsIdentity(turned.In.ContainingType))
                    return $"{said}, because `{turned.In.ContainingType.Name}` isn't a simulated class. Make `{method}` static, or move it to a simulated class.";
                if (turned.Of is IParameterSymbol of && !IsIdentity(of.Type))
                {
                    if (!IsEntityObject(of.Type))
                    {
                        return $"{said}, because `{of.Name}` can be any `{of.Type.Name}`. Give it the simulated class as its type"
                            + (turned.Class != null && !IsIdentityBase(turned.Class) ? $" (`{turned.Class.Name} {of.Name}`)" : "")
                            + (turned.At is InvocationExpressionSyntax ? $", or make it `GameObject {of.Name}` and pass the object's `gameObject`." : ".");
                    }
                    string words = turned.At is InvocationExpressionSyntax set ? HandedUnitysWords(ReceiverOf(set), turned.Model) : "";
                    if (words != "")
                        return said + words + ".";
                }
                // ...and what else it asks that only Unity has
                var body = turned.In.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().First(s => s.Body != null || s.ExpressionBody != null);
                foreach (var part in body.DescendantNodes().OfType<ExpressionSyntax>())
                {
                    if (turned.At.Span.Contains(part.Span) || !AsksUnity(part, turned.Model))
                        continue;
                    return $"{said}, because it uses `{Brief(FirstAsked(part, turned.Model))}` too. Move that to a method of its own, and call it in a `View`.";
                }
                return $"{said}. Write the `SetActive` in the simulated code that calls it.";
            }
            return null;
        }

        // What PCS0548 adds of a line that turns, or asks whether it is on, the object of a component of Unity's in a field
        // (`bulb.gameObject.SetActive(false)`, `Hide(bulb.gameObject)`): a GameObject field's turn is the match's
        // (Identity.Objects, TurnedInUse), and a Light's or a Renderer's object is none the simulation has. Empty for any
        // other line.
        string TurnedFieldWords(SyntaxNode line, CachedModel m)
        {
            if (IsGodotHost)
                return "";
            foreach (var node in line.DescendantNodesAndSelf().OfType<ExpressionSyntax>())
            {
                var symbol = m.GetSymbolInfo(node).Symbol;
                if (IsActiveMember(symbol) && ComponentField(ReceiverOf(node)) is ExpressionSyntax of)
                    return Words(of, $"write `{of}.{symbol.Name}{(symbol is IMethodSymbol ? "(...)" : "")}`");
                if (node is InvocationExpressionSyntax call)
                    foreach (var given in call.ArgumentList.Arguments.Select(a => a.Expression).Concat(new[] { ReceiverOf(call) }))
                        if (ComponentField(given) is ExpressionSyntax field && TurnBelow(call, m, NoneTurned, given) != null)
                            return Words(field, $"pass `{field}`");
            }
            return "";

            // The field of `bulb.gameObject`
            ExpressionSyntax ComponentField(ExpressionSyntax e) =>
                e != null && m.GetSymbolInfo(Strip(e)).Symbol is IPropertySymbol { Name: "gameObject" } object_ && IsUnity(object_.ContainingType) && ReceiverOf(Strip(e)) is ExpressionSyntax on
                && m.GetSymbolInfo(Strip(on)).Symbol is ISymbol field && (field is IFieldSymbol || field is IPropertySymbol) && IsIdentity(field.ContainingType)
                && field.DeclaringSyntaxReferences.Length > 0 && !SimulatedObject(on, m) ? Strip(on) : null;

            string Words(ExpressionSyntax e, string here) =>
                $" To turn it on or off for everyone in the match instead, use `GameObject` as the type of `{e}`, and {here}.";
        }
    }
}
