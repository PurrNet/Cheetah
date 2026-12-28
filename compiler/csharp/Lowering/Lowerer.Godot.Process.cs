// Nodes that a Godot .NET game's simulated C# turns off and on by Godot's own `ProcessMode`:
// `Door.ProcessMode = Node.ProcessModeEnum.Disabled;`, `SetDeferred(Node.PropertyName.ProcessMode, ...)`, and `CanProcess()`
// read. GDScript's do the same (godot/addons/purr/build/purr_lower_off.gd): packages/godot/process.purr turns them. That a
// tick leaves out the nodes that are off, and that one put under another is looked at again, is written into the game's
// Purr by the bake (purr_lower_off.gd, `into`), which knows the nodes saved Disabled too.

using System;
using System.Globalization;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsGodotProcessMode(ISymbol symbol) =>
            symbol is IPropertySymbol { Name: "ProcessMode" } && symbol.ContainingType?.Name == "Node" && IsGodot(symbol.ContainingType);

        static bool IsGodotProcessEnum(ITypeSymbol type) =>
            type is INamedTypeSymbol { Name: "ProcessModeEnum", TypeKind: TypeKind.Enum } && type.ContainingType?.Name == "Node" && IsGodot(type.ContainingType);

        static bool IsGodotCanProcess(IMethodSymbol method) =>
            method.Name == "CanProcess" && method.ContainingType?.Name == "Node" && IsGodot(method.ContainingType);

        // `SetDeferred("process_mode", ...)` and `SetDeferred(Node.PropertyName.ProcessMode, ...)`
        static bool IsGodotProcessDeferred(InvocationExpressionSyntax call, IMethodSymbol method, SemanticModel m)
        {
            if (method.Name != "SetDeferred" || !IsGodot(method.ContainingType) || call.ArgumentList.Arguments.Count != 2)
                return false;
            var named = Strip(call.ArgumentList.Arguments[0].Expression);
            return m.GetConstantValue(named) is { HasValue: true, Value: "process_mode" }
                || named is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ProcessMode" } } } property && property.Expression.ToString().EndsWith("PropertyName", StringComparison.Ordinal);
        }

        // The facts of a node's `ProcessMode`, `CanProcess()` and SetDeferred of it: the World's, by the node's entity
        static void GodotLearnProcess(Facts f, bool self, bool write)
        {
            f.World = Max(f.World, write ? Access.Write : Access.Read);
            if (self) f.Entity = true;
        }

        // A mode by its name: Godot's number for it. Null for any other name
        string GodotProcessConstant(SyntaxNode at, IFieldSymbol named)
        {
            if (!IsGodotProcessEnum(named.ContainingType))
                return null;
            if (named.Name == "WhenPaused")
                return RefuseAt(at, "PGC0014", "The match isn't paused by `GetTree().Paused`, so `ProcessModeEnum.WhenPaused` has no meaning in it. Use `Disabled` to turn a node off and `Inherit` to turn it on.");
            return Convert.ToInt64(named.ConstantValue, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture);
        }

        // The node's entity, or null where the match has no mode of it, which is said
        string GodotProcessNode(SyntaxNode at, ExpressionSyntax receiver)
        {
            bool self = SelfEntity(receiver, code);
            var type = self ? code.Identity : model.GetTypeInfo(receiver).Type;
            if (GodotIsComponent(type))
            {
                RefuseAt(at, "PGC0014", $"{type.Name} derives from SimulatedComponent, which runs with the node it is under and has no `ProcessMode` of its own in the match. Set it on that node.");
                return null;
            }
            if (!self && !IsGodotEntityValue(receiver))
                return null;
            return self ? OwnEntity(at) : EntityText(receiver);
        }

        // `ProcessMode` read. Null for any other member, and for one of a node the match has nothing of
        string GodotProcessRead(ExpressionSyntax m, ISymbol symbol)
        {
            if (code == null || !IsGodotProcessMode(symbol))
                return null;
            if (IsWritten(m))
                return RefuseAt(m, "PGC0014", $"Set `{m}` whole, on a line of its own: `{m} = Node.ProcessModeEnum.Disabled;`.");
            var receiver = ReceiverOf(m);
            if (GodotProcessNode(m, receiver) is string node)
                return "Godot.ProcessModeOf(" + TheWorld(m) + ", " + node + ")";
            return GodotIsComponent(SelfEntity(receiver, code) ? code.Identity : model.GetTypeInfo(receiver).Type) ? "0" : null;
        }

        // `CanProcess()`, and SetDeferred of the mode, which is the assignment: a node's ticks and its body go off once the
        // tick's code has run, either way. Null for any other call
        string GodotProcessCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (code == null)
                return null;
            bool asks = IsGodotCanProcess(method);
            if (!asks && !IsGodotProcessDeferred(call, method, model))
                return null;
            var receiver = ReceiverOf(call);
            if (!(GodotProcessNode(call, receiver) is string node))
                return GodotIsComponent(SelfEntity(receiver, code) ? code.Identity : model.GetTypeInfo(receiver).Type) ? asks ? "false" : "" : null;
            if (asks)
                return "!" + TheWorld(call) + ".Has<Godot.ProcessOff>(" + node + ")";
            var given = Strip(call.ArgumentList.Arguments[1].Expression);
            // (a Variant takes a number: `(int)Node.ProcessModeEnum.Disabled`)
            if (given is CastExpressionSyntax cast && IsGodotProcessEnum(model.GetTypeInfo(cast.Expression).Type))
                given = Strip(cast.Expression);
            if (!IsGodotProcessEnum(model.GetTypeInfo(given).Type) || !(call.Parent is ExpressionStatementSyntax or ArrowExpressionClauseSyntax))
                return RefuseAt(call, "PGC0014", "Give `SetDeferred` one of Godot's modes, on a line of its own: `SetDeferred(Node.PropertyName.ProcessMode, (int)Node.ProcessModeEnum.Disabled);`.");
            return "Godot.SetProcessMode(" + TheWorld(call) + ", " + node + ", " + Expression(given) + ")";
        }

        // `Door.ProcessMode = mode;`, a statement of its own. False for any other assignment
        bool GodotProcessWritten(AssignmentExpressionSyntax set, SyntaxNode at, int depth)
        {
            var left = Strip(set.Left);
            if (!IsGodotProcessMode(model.GetSymbolInfo(left).Symbol))
                return false;
            var receiver = left is MemberAccessExpressionSyntax m ? m.Expression : null;
            string node = GodotProcessNode(set, receiver);
            if (node == null)
                return GodotIsComponent(SelfEntity(receiver, code) ? code.Identity : model.GetTypeInfo(receiver).Type);
            string line = set.IsKind(SyntaxKind.SimpleAssignmentExpression)
                ? "Godot.SetProcessMode(" + TheWorld(set) + ", " + node + ", " + Expression(set.Right) + ")"
                : RefuseAt(set, "PGC0014", $"Set `{left}` whole: `{left} = Node.ProcessModeEnum.Disabled;`.");
            From(at);
            Line(depth, line + ";");
            return true;
        }
    }
}
