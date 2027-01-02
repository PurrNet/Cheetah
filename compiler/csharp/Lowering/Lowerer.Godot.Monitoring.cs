// An Area's `Monitoring` in the match, as a Godot .NET game's simulated C# reads and sets it: `Monitoring = false;`,
// `Trap.Monitoring |= on;`, `Trap.SetDeferred(Area3D.PropertyName.Monitoring, true);`. While it's off nothing comes into the Area, and what was in it
// leaves, as in Godot. GDScript's do the same (godot/addons/purr/build/purr_lower_monitoring.gd): packages/godot/filters.purr
// has the rule. The scene's own is written by the bake.

using System;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsGodotMonitoring(ISymbol symbol) =>
            symbol is IPropertySymbol { Name: "Monitoring" } && symbol.ContainingType?.Name is "Area3D" or "Area2D" && IsGodot(symbol.ContainingType);

        // `SetDeferred("monitoring", ...)` and `SetDeferred(Area3D.PropertyName.Monitoring, ...)`
        static bool IsGodotMonitoringDeferred(InvocationExpressionSyntax call, IMethodSymbol method, SemanticModel m)
        {
            if (method == null || method.Name != "SetDeferred" || !IsGodot(method.ContainingType) || call.ArgumentList.Arguments.Count != 2)
                return false;
            var named = Strip(call.ArgumentList.Arguments[0].Expression);
            return m.GetConstantValue(named) is { HasValue: true, Value: "monitoring" }
                || named is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Monitoring" } } } property && property.Expression.ToString().EndsWith("PropertyName", StringComparison.Ordinal);
        }

        // The facts of an Area's `Monitoring` and SetDeferred of it: its own layers', or the World's by the node's entity
        void GodotLearnMonitoring(Facts f, bool self, bool write)
        {
            godotHasLayers = true;
            if (self) f.GodotLayers = Max(f.GodotLayers, write ? Access.Write : Access.Read);
            else f.World = Max(f.World, write ? Access.Write : Access.Read);
        }

        // `Monitoring` read. Null for any other member, and for one of a node the match has nothing of
        string GodotMonitoringRead(ExpressionSyntax m, ISymbol symbol)
        {
            if (code == null || !IsGodotMonitoring(symbol))
                return null;
            if (IsWritten(m))
                return RefuseAt(m, "PCS0515", $"Set `{m}` on a line of its own: `{m} = false;`.");
            var receiver = ReceiverOf(m);
            return SelfEntity(receiver, code) || IsGodotEntityValue(receiver) ? GodotMonitoringOf(m, receiver) : null;
        }

        string GodotMonitoringOf(SyntaxNode at, ExpressionSyntax receiver) =>
            SelfEntity(receiver, code) ? "!" + LayersHere + ".deaf" : "Godot.Monitoring(" + TheWorld(at) + ", " + EntityText(receiver) + ")";

        // `Trap.Monitoring = on;` and `Trap.SetDeferred("monitoring", on);`, a statement of its own: the match's step is after
        // the code either way. False for any other line, and for a node the match has nothing of
        bool GodotMonitoringWritten(ExpressionSyntax e, SyntaxNode at, int depth)
        {
            ExpressionSyntax receiver, value;
            string joined = null;
            if (e is AssignmentExpressionSyntax set && IsGodotMonitoring(model.GetSymbolInfo(Strip(set.Left)).Symbol))
            {
                receiver = Strip(set.Left) is MemberAccessExpressionSyntax m ? m.Expression : null;
                value = set.Right;
                if (!set.IsKind(SyntaxKind.SimpleAssignmentExpression)) // (a bool's are `|=`, `&=` and `^=`)
                    joined = set.OperatorToken.Text.TrimEnd('=');
            }
            else if (e is InvocationExpressionSyntax call && IsGodotMonitoringDeferred(call, model.GetSymbolInfo(call).Symbol as IMethodSymbol, model))
            {
                receiver = ReceiverOf(call);
                value = call.ArgumentList.Arguments[1].Expression;
            }
            else
                return false;
            bool self = SelfEntity(receiver, code);
            if (!self && !IsGodotEntityValue(receiver))
                return false;
            string on = Expression(value);
            if (joined != null)
                on = GodotMonitoringOf(e, receiver) + " " + joined + " (" + on + ")";
            From(at);
            if (self)
            {
                Line(depth, $"{LayersHere}.deaf = !({on});");
                Line(depth, $"Godot.SetFilter({FilterHere}, {LayersHere}.layer, Godot.Hears({LayersHere}), true);");
            }
            else
                Line(depth, $"Godot.SetMonitoring({TheWorld(e)}, {EntityText(receiver)}, {on});");
            return true;
        }
    }
}
