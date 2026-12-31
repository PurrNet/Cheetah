// A StaticBody's or an AnimatableBody's `ConstantLinearVelocity` and `ConstantAngularVelocity` in the match, as a Godot .NET
// game's simulated C# reads and sets them: `ConstantLinearVelocity = new Vector3(2, 0, 0);`, `Belt.ConstantLinearVelocity *= 0.5f;`,
// `Belt.SetDeferred(StaticBody3D.PropertyName.ConstantLinearVelocity, speed);`. What's on it is carried as by one that goes so
// fast, and it stays where it is (Belt in packages/box3d and box2d). GDScript's do the same
// (godot/addons/purr/build/purr_lower_belt.gd). The scene's own are written by the bake.

using System;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsGodotBeltName(string name) => name is "ConstantLinearVelocity" or "ConstantAngularVelocity";

        static bool IsGodotBelt(ISymbol symbol) =>
            symbol is IPropertySymbol && IsGodotBeltName(symbol.Name) && symbol.ContainingType?.Name is "StaticBody3D" or "StaticBody2D" && IsGodot(symbol.ContainingType);

        static string GodotBeltComponent(bool flat) => flat ? "Box2D.Belt" : "Box3D.Belt";

        static string GodotBeltField(string name) => name == "ConstantLinearVelocity" ? "velocity" : "spin";

        // `SetDeferred("constant_linear_velocity", ...)` and `SetDeferred(StaticBody3D.PropertyName.ConstantLinearVelocity, ...)`:
        // the property's name, or null
        static string GodotBeltDeferred(InvocationExpressionSyntax call, IMethodSymbol method, SemanticModel m)
        {
            if (method == null || method.Name != "SetDeferred" || !IsGodot(method.ContainingType) || call.ArgumentList.Arguments.Count != 2)
                return null;
            var named = Strip(call.ArgumentList.Arguments[0].Expression);
            if (m.GetConstantValue(named) is { HasValue: true, Value: string said })
                return said switch { "constant_linear_velocity" => "ConstantLinearVelocity", "constant_angular_velocity" => "ConstantAngularVelocity", _ => null };
            return named is MemberAccessExpressionSyntax property && IsGodotBeltName(property.Name.Identifier.ValueText) && property.Expression.ToString().EndsWith("PropertyName", StringComparison.Ordinal)
                ? property.Name.Identifier.ValueText : null;
        }

        void GodotLearnBelt(Facts f, bool write)
        {
            godotHasBelts = true;
            f.World = Max(f.World, write ? Access.Write : Access.Read);
        }

        // One of the two read. Null for any other member, and for one of a node the match has nothing of
        string GodotBeltRead(ExpressionSyntax m, ISymbol symbol)
        {
            if (code == null || !IsGodotBelt(symbol))
                return null;
            var receiver = ReceiverOf(m);
            bool self = SelfEntity(receiver, code);
            if (!self && !IsGodotEntityValue(receiver))
                return null;
            if (IsWritten(m))
                return RefuseAt(m, "PCS0515", $"Set `{m}` on a line of its own: `{m} = ...;`.");
            string component = GodotBeltComponent(symbol.ContainingType.Name == "StaticBody2D");
            string its = !self ? GodotRead(component, receiver, m, EntityText(receiver))
                : godotEdit.component == component && godotEdit.entity == OwnEntity(m) ? godotEdit.label
                : TheWorld(m) + ".Get<" + component + ">(" + OwnEntity(m) + ")";
            return its + "." + GodotBeltField(symbol.Name);
        }

        // What a line sets of a belt: the node (null for the code's own), the property's name, and what with: `=`, `+=` and
        // the like by a value, which `++` and `--` have none of
        static (ExpressionSyntax On, string Name, string By, ExpressionSyntax Value, bool Flat)? GodotBeltStep(ExpressionSyntax e, SemanticModel m)
        {
            ExpressionSyntax left = e switch
            {
                AssignmentExpressionSyntax set => set.Left,
                PostfixUnaryExpressionSyntax { RawKind: (int)SyntaxKind.PostIncrementExpression or (int)SyntaxKind.PostDecrementExpression } post => post.Operand,
                PrefixUnaryExpressionSyntax { RawKind: (int)SyntaxKind.PreIncrementExpression or (int)SyntaxKind.PreDecrementExpression } pre => pre.Operand,
                _ => null,
            };
            if (left != null)
            {
                var symbol = m.GetSymbolInfo(Strip(left)).Symbol;
                if (!IsGodotBelt(symbol))
                    return null;
                string by = e is AssignmentExpressionSyntax a ? a.OperatorToken.Text : e.RawKind is (int)SyntaxKind.PostIncrementExpression or (int)SyntaxKind.PreIncrementExpression ? "+=" : "-=";
                return ((Strip(left) as MemberAccessExpressionSyntax)?.Expression, symbol.Name, by, (e as AssignmentExpressionSyntax)?.Right, symbol.ContainingType.Name == "StaticBody2D");
            }
            if (e is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && GodotBeltDeferred(call, method, m) is string name)
            {
                var on = ReceiverOf(call);
                for (var type = on == null ? m.GetEnclosingSymbol(call.SpanStart)?.ContainingType : m.GetTypeInfo(on).Type; type != null; type = type.BaseType)
                    if (type.Name is "StaticBody3D" or "StaticBody2D" && IsGodot(type))
                        return (on, name, "=", call.ArgumentList.Arguments[1].Expression, type.Name == "StaticBody2D");
            }
            return null;
        }

        // `Belt.ConstantLinearVelocity = speed;` and `Belt.SetDeferred("constant_linear_velocity", speed);`, a statement of its own:
        // the match's step is after the code either way. False for any other line, and for a node the match has nothing of
        bool GodotBeltWritten(ExpressionSyntax e, SyntaxNode at, int depth)
        {
            if (!(GodotBeltStep(e, model) is var (on, name, by, value, flat)))
                return false;
            bool self = SelfEntity(on, code);
            if (!self && !IsGodotEntityValue(on))
                return false;
            string component = GodotBeltComponent(flat);
            if (ParallelEditRefused(e, component))
                return true;
            string entity = self ? OwnEntity(e) : EntityText(on), edit = Fresh("purrEd");
            string given = value == null ? "1.0" : GodotEditValue(value, component, entity, edit);
            From(at);
            Line(depth, $"{TheWorld(e)}.Edit<{component}>({entity}, {edit}) {{ {edit}.{GodotBeltField(name)} {by} {given}; }}");
            return true;
        }

        // Whether the game's simulated code sets a belt's speed anywhere: this machine's nodes have what the scene says till then
        bool? godotSetsBelts;
        bool GodotSetsBelts() => godotSetsBelts ??= compilation.SyntaxTrees.Any(tree => tree.GetRoot().DescendantNodes().OfType<IdentifierNameSyntax>().Any(id =>
            IsGodotBeltName(id.Identifier.ValueText)
            && (IsWritten(id.Parent is MemberAccessExpressionSyntax member && member.Name == id ? member : id) || id.Ancestors().OfType<InvocationExpressionSyntax>().FirstOrDefault()?.Expression.ToString().EndsWith("SetDeferred", StringComparison.Ordinal) == true)));
    }
}
