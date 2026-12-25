// `View(() => ...)`: this machine's lines inside simulated code, said where they stand. The
// statement is one run of the once machinery (Identity.Shown): the simulation sends a made event at the line, carrying
// what the lambda reads of the simulation as it is there; the generator writes the lambda's body as the run's plain
// method (Generator.Shown.cs); Unity's runner plays it on each machine as it hears the event, as predicted, or with
// `verified: true` once the server confirmed the tick. Nothing is sorted or kept true here: the developer said which
// lines are this machine's, and the lambda is all of them.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A call of SimulatedIdentity.View, as a statement or as a method's `=>`
        static bool IsViewCall(SyntaxNode node, CachedModel m, out InvocationExpressionSyntax call)
        {
            call = (node as ExpressionStatementSyntax)?.Expression as InvocationExpressionSyntax ?? node as InvocationExpressionSyntax;
            return call != null && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && method.Name == "View" && IsIdentityBase(method.ContainingType);
        }

        // Whether a node is in a `View(...)`'s lambda: this machine's plain C#, no line of the simulation's
        static bool InViewLambda(SyntaxNode node, CachedModel m) =>
            node.Ancestors().OfType<LambdaExpressionSyntax>().Any(lambda =>
                lambda.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax view && IsViewCall(view, m, out _));

        // The View call a line of View's is
        static InvocationExpressionSyntax ViewCallOf(ShownLine line) =>
            (line.Node as ExpressionStatementSyntax)?.Expression as InvocationExpressionSyntax ?? line.Node as InvocationExpressionSyntax;

        // `View(...)` as a run of its own: its lambda's statements are the lines the plain half runs
        ShownLine ViewLine(Facts f, SyntaxNode node, InvocationExpressionSyntax call)
        {
            var m = f.Model;
            var line = new ShownLine { Node = node, Explicit = true };
            f.Out[node] = line;
            f.Shown.Add(line);
            var arguments = call.ArgumentList.Arguments;
            var lambda = arguments.Count > 0 ? Strip(arguments[arguments.Count - 1].Expression) as AnonymousFunctionExpressionSyntax : null;
            if (lambda == null)
            {
                Refuse(line, call, "PCS0549", $"`View` needs a lambda. Write `View(() => {Brief(arguments.Count > 0 ? arguments[arguments.Count - 1].Expression : call)}());`.");
                return line;
            }
            if (arguments.Count == 2)
            {
                var said = m.GetConstantValue(arguments[0].Expression);
                if (said.HasValue && said.Value is bool verified)
                    line.Verified = verified;
                else
                    Refuse(line, arguments[0], "PCS0549", $"`{arguments[0].Expression}` must be a constant. Choose with an `if` between `View(verified: true, () => ...)` and `View(() => ...)`.");
            }
            if (line.Refused)
                return line;
            line.Body = lambda.Block != null ? lambda.Block.Statements.Cast<SyntaxNode>().ToList() : new List<SyntaxNode> { lambda.ExpressionBody };
            foreach (var inner in lambda.Under<InvocationExpressionSyntax>())
            {
                if (IsViewCall(inner, m, out _))
                {
                    Refuse(line, inner, "PCS0549", "This is already inside a `View(...)`. Write its lines without another `View`.");
                    return line;
                }
            }
            // What would leave Unity's objects other than the match has them, as a class's view says it (Identity.Views,
            // UnityChange): a simulated object turned on or off or moved, a simulated class turned on or off, an object
            // made from a prefab of the simulation's
            foreach (var part in lambda.DescendantNodes())
            {
                if (part is InvocationExpressionSyntax change && GodotSceneChangeHere(change, m.GetSymbolInfo(change).Symbol as IMethodSymbol, "`View(...)`") is string scene)
                {
                    Refuse(line, part, "PGC0009", scene);
                    return line;
                }
                if ((part is InvocationExpressionSyntax || part is AssignmentExpressionSyntax)
                    && UnityChange(part, m, "`View(...)`", "simulated code, outside the `View`") is string unity)
                {
                    Refuse(line, part, "PCS0553", unity);
                    return line;
                }
                // ...and an IK goal of the match's animator, which would hold for a frame (Unity.Animator)
                if (part is InvocationExpressionSyntax set && AnimatorIKLocal(set, m, "`View(...)`", false) is string ik)
                {
                    Refuse(line, part, "PCS0533", ik);
                    return line;
                }
            }
            ClassData(f, line);
            if (!line.Refused)
                ViewSets(f, line, call);
            if (!line.Refused)
                SimulationCalls(f, line);
            if (!line.Refused)
                ViewPhysics(f, line);
            if (!line.Refused)
                Values(f, line);
            return line;
        }

        // A lambda of View's changes nothing of the simulation: it runs after the tick, on each machine, as plain C#. A
        // [Local] field, Unity's objects and the lambda's own locals are this machine's, which it may set.
        void ViewSets(Facts f, ShownLine line, InvocationExpressionSyntax call)
        {
            var m = f.Model;
            foreach (var target in Writes(call))
            {
                var symbol = m.GetSymbolInfo(Strip(target)).Symbol;
                if (symbol is IFieldSymbol || symbol is IPropertySymbol)
                {
                    if (!symbol.IsStatic && IsIdentity(symbol.ContainingType) && FieldKind(symbol) == "local")
                        continue;
                }
                var place = SimulationPlace(target, f, line);
                if (place == null)
                    continue;
                Refuse(line, target, "PCS0541", $"`View(...)` can't set {place}. Set it before the `View`, in simulated code.");
                return;
            }
        }

        // The simulation's physics in a lambda of View's would move a body on each machine by itself, where the
        // simulation moves them: what it reads of the entity's own body is handed (Value), anything else is refused.
        // Unity's navigation would move an agent so, and says what works today (NavigationWords). Unity's own Rigidbody
        // and joints are Unity's physics', which the match has none of (Unity.Physics.Own): plain C# there, as any object
        // of Unity's is.
        void ViewPhysics(Facts f, ShownLine line)
        {
            var m = f.Model;
            foreach (var part in line.Body.SelectMany(b => b.DescendantNodesAndSelf()))
            {
                if (!(part is InvocationExpressionSyntax call) || !(call.Expression is MemberAccessExpressionSyntax on))
                    continue;
                var type = m.GetTypeInfo(on.Expression).Type;
                if (type == null || !(IsPhysics(type) || HoldsKeptBodies(type)) || UnitysOwn(type) != null)
                    continue;
                Refuse(line, call, "PCS0543", NavigationWords(type, $"`{Brief(call)}`")
                    ?? $"`{Brief(call)}` uses physics, which only simulated code can do. Call it before the `View`, keep the result in a local and use that inside.");
                return;
            }
        }
    }
}
