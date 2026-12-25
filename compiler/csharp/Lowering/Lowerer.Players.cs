// A player of a match in game C#: PurrNet's own PlayerID (`using PurrNet;`), which the simulation has as its PlayerID,
// a player's place in the match and the same on every machine. Simulated code keeps one, compares two and keys a
// map by one. What PurrNet knows of a player beyond that (its id on the network, whether it is a bot, the server) is
// this machine's to read: in plain C# a simulated PlayerID field reads as the player PurrNet has.

using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // What an expression of PurrNet's PlayerID's own members says in the simulation; null for any other
        string PlayerMember(ExpressionSyntax e)
        {
            switch (e)
            {
                // `a.Equals(b)` of two players is `a == b`
                case InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax on && call.ArgumentList.Arguments.Count == 1
                        && model.GetSymbolInfo(call).Symbol is IMethodSymbol equals && equals.Name == "Equals" && IsPlayerID(equals.ContainingType)
                        && IsPlayerID(equals.Parameters[0].Type):
                    return "(" + Expression(on.Expression) + " == " + Expression(call.ArgumentList.Arguments[0].Expression) + ")";
                case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol method && method.IsStatic && IsPlayerID(method.ContainingType):
                    return RefuseAt(call, "PCS0586", $"`PlayerID.{method.Name}` isn't available in simulated code. Use the `PlayerID` from a [Sender] parameter or `PlayerJoined`.");
                // Godot's PlayerID is the package's own struct, whose number only plain C# reads
                case InvocationExpressionSyntax call when IsGodotHost && call.Expression is MemberAccessExpressionSyntax on && call.ArgumentList.Arguments.Count == 1
                        && model.GetSymbolInfo(call).Symbol is IMethodSymbol equals && equals.Name == "Equals" && IsPurr(equals.ContainingType, "PlayerID") && IsPurr(equals.Parameters[0].Type, "PlayerID"):
                    return "(" + Expression(on.Expression) + " == " + Expression(call.ArgumentList.Arguments[0].Expression) + ")";
                case MemberAccessExpressionSyntax m when IsGodotHost && model.GetSymbolInfo(m).Symbol is IPropertySymbol number && IsPurr(number.ContainingType, "PlayerID"):
                    return RefuseAt(m, "PCS0586", $"`{m}` can only be read in [View], `View(() => ...)` or an [On<T>, Local] method. In simulated code, compare PlayerIDs directly, or use `{m.Expression} == default` for no player.");
                case MemberAccessExpressionSyntax m when model.GetSymbolInfo(m).Symbol is ISymbol member && (member is IPropertySymbol || member is IFieldSymbol) && IsPlayerID(member.ContainingType):
                    return RefuseAt(m, "PCS0586", member.Name == "Server"
                        ? "`PlayerID.Server` isn't a player in the match. Use `default` for no player: `if (owner == default)`."
                        : member.Name == "isServer"
                        ? $"`{m}` isn't available in simulated code, because the server isn't a player. Use `{m.Expression} == default` to check for no player."
                        : $"`{m}` can only be read in [View], `View(() => ...)` or an [On<T>, Local] method. In simulated code, compare PlayerIDs directly.");
                case BaseObjectCreationExpressionSyntax made when IsPlayerID(model.GetTypeInfo(made).Type) || IsGodotHost && IsPurr(model.GetTypeInfo(made).Type, "PlayerID"):
                    return RefuseAt(made, "PCS0586", "You can't create a `PlayerID` in simulated code. Use one from a [Sender] parameter or `PlayerJoined`, or `default` for no player.");
            }
            return null;
        }
    }
}
