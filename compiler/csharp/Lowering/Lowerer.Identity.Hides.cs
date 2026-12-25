// The objects this machine's own code turns off (`stickUp.SetActive(raised);` in a [View], a `View(...)`, a [ViewCall] or
// an Update): Unity's, which the match knows nothing of. So an object a player no longer sees is in the match as before,
// where a collider on it goes on touching. Nothing in the C# says whether the object the Inspector puts in the field has
// one, so the class's facts name the field (`"hides"`) and the build, which has both, says it (compiler/cli/unity_hides.inc)

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string TurnsActive = "SetActive";

        // A call that turns an object off or on, what it has the object from, as its words say, and whether that is one of
        // several (`sticks[i]`)
        sealed class ActiveTurn
        {
            public InvocationExpressionSyntax Call;
            public ExpressionSyntax From;
            public bool OneOfMany;
            public CachedModel Model;
        }

        Dictionary<string, List<ActiveTurn>> activeTurns; // By the name of what each is had from, once asked

        // A field's fact: `, "hides": "object"` where the game's code may turn off the object in it, `"list"` where it may
        // turn off one of those in it. A field of the match's holds an entity, whose turns are the match's (Identity.Active).
        string HidesFact(ISymbol member, ITypeSymbol type, string kind)
        {
            if (kind == "state" || !(activeTurns ??= ActiveTurns()).TryGetValue(member.Name, out var turns))
                return "";
            bool many = ElementOf(type) != null;
            return turns.Any(t => t.OneOfMany == many && MayTurnOff(t, member)) ? ", \"hides\": " + Json(many ? "list" : "object") : "";
        }

        // Every such call of the game's, plain C#'s too, with nothing bound: a game's menus have many, and few are asked of
        Dictionary<string, List<ActiveTurn>> ActiveTurns()
        {
            var turns = new Dictionary<string, List<ActiveTurn>>(StringComparer.Ordinal);
            foreach (var tree in GameTrees(TurnsActive))
            {
                var m = ModelOf(tree);
                foreach (var name in m.Named(TurnsActive))
                {
                    if (!(name.Parent is ExpressionSyntax access) || !(access.Parent is InvocationExpressionSyntax call) || call.Expression != access)
                        continue;
                    var turn = new ActiveTurn { Call = call, Model = m, From = HadFrom(ReceiverOf(call), out bool oneOfMany), OneOfMany = oneOfMany };
                    if (!(LastName(turn.From) is string from))
                        continue;
                    if (!turns.TryGetValue(from, out var same))
                        turns.Add(from, same = new List<ActiveTurn>());
                    same.Add(turn);
                }
            }
            return turns;
        }

        static bool MayTurnOff(ActiveTurn turn, ISymbol member) =>
            SymbolEqualityComparer.Default.Equals(turn.Model.GetSymbolInfo(turn.From).Symbol?.OriginalDefinition, member.OriginalDefinition)
            && IsActiveMember(turn.Model.GetSymbolInfo(turn.Call).Symbol)
            && !(turn.Call.ArgumentList.Arguments.Count == 1 && turn.Model.GetConstantValue(turn.Call.ArgumentList.Arguments[0].Expression).Value is true);

        // What an object is had from: itself (`stick`, `this.stick`), its component's object (`stick.gameObject`,
        // `stick.transform`), the list it is one of (`sticks[i]`, `sticks?[i]`), or the one a `foreach` goes through
        static ExpressionSyntax HadFrom(ExpressionSyntax e, out bool oneOfMany)
        {
            oneOfMany = false;
            while (true)
            {
                e = Strip(e);
                switch (e)
                {
                    case CastExpressionSyntax cast:
                        e = cast.Expression;
                        continue;
                    case ElementAccessExpressionSyntax element:
                        oneOfMany = true;
                        e = element.Expression;
                        continue;
                    case ElementBindingExpressionSyntax binding:
                        oneOfMany = true;
                        e = AskedOf(binding);
                        continue;
                    case IdentifierNameSyntax local when LoopOf(local) is ForEachStatementSyntax loop:
                        oneOfMany = true;
                        e = loop.Expression;
                        continue;
                }
                if (!(ReceiverOf(e) is ExpressionSyntax component) || !(LastName(e) is "gameObject" || LastName(e) is "transform"))
                    return e;
                e = component;
            }
        }

        // The `foreach` whose item a name in its body is, or null
        static ForEachStatementSyntax LoopOf(IdentifierNameSyntax name) =>
            name.Ancestors().OfType<ForEachStatementSyntax>()
                .FirstOrDefault(loop => loop.Identifier.ValueText == name.Identifier.ValueText && loop.Statement.Span.Contains(name.Span));
    }
}
