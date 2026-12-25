// What a Godot character's moves met: MoveAndCollide, MoveAndSlide's slide collisions and how far it went, and Godot's
// KinematicCollision3D and 2D read as values, as GDScript's are (purr_lower_ctx.gd, COLLIDES).

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    partial class Lowerer
    {
        static readonly HashSet<string> GodotCollides = new HashSet<string>(StringComparer.Ordinal)
        {
            "MoveAndCollide", "GetSlideCollisionCount", "GetSlideCollision", "GetLastSlideCollision", "GetRealVelocity", "GetLastMotion",
        };

        static bool IsGodotCollision(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name is "KinematicCollision3D" or "KinematicCollision2D" && IsGodot(n);

        static bool IsGodotCollides(IMethodSymbol method) => IsGodot(method.ContainingType) && GodotCollides.Contains(method.Name);

        void GodotLearnCollides(Facts f, IMethodSymbol method, bool self, ITypeSymbol nodeType)
        {
            if (!self) return;
            bool moves = method.Name == "MoveAndCollide";
            if (IsGodotCharacter3D(nodeType))
            {
                f.GodotChar3D = Max(f.GodotChar3D, moves ? Access.Write : Access.Read);
                if (!moves) return;
                f.GodotBody3D = Access.Write;
                Raise(ref f.Physics, Access.Read);
                f.Time = true;
            }
            else if (IsGodotCharacter2D(nodeType))
            {
                f.GodotChar2D = Max(f.GodotChar2D, moves ? Access.Write : Access.Read);
                if (!moves) return;
                f.GodotBody2D = Access.Write;
                Raise(ref f.Physics2D, Access.Read);
                f.Time = true;
            }
        }

        string GodotCollidesCall(InvocationExpressionSyntax call, IMethodSymbol method, bool self, ITypeSymbol nodeType)
        {
            bool three = self && IsGodotCharacter3D(nodeType);
            if (!three && !(self && IsGodotCharacter2D(nodeType)))
                return RefuseAt(call, "PGC0003",
                    $"`{method.Name}()` can only be called on this entity's own `SimulatedCharacterBody3D` or `SimulatedCharacterBody2D`.");
            var args = call.ArgumentList.Arguments;
            string most = "";
            if (method.Name == "MoveAndCollide")
                foreach (var arg in args.Where(a => GodotParameter(method, args, a)?.Name != "motion"))
                    switch (GodotParameter(method, args, arg)?.Name, model.GetConstantValue(arg.Expression).Value)
                    {
                        case ("maxCollisions", _): most = ", " + Expression(arg.Expression); break; // How many contacts it keeps
                        case ("testOnly" or "recoveryAsCollision", false): break;
                        case ("safeMargin", float margin) when margin == (three ? 0.001f : 0.08f): break;
                        default:
                            return RefuseAt(arg, "PGC0003", "In simulated code `MoveAndCollide` moves the body, by its Safe Margin. Give it the motion alone"
                                + (three ? ", and how many contacts to keep: `MoveAndCollide(motion, maxCollisions: 4)`." : "."));
                    }
            switch (method.Name)
            {
                case "MoveAndCollide":
                    return "Godot.MoveAndCollide(" + (three ? code.PhysicsName : code.Physics2DName) + ", body, character, "
                        + Expression(args.First(a => GodotParameter(method, args, a)?.Name == "motion").Expression) + ", " + code.TimeName + ".dt" + most + ")";
                case "GetSlideCollisionCount": return "character.slid.count";
                case "GetSlideCollision": return "character.slid[" + Expression(args[0].Expression) + "]";
                case "GetLastSlideCollision": return "Godot.LastSlid(character.slid)";
                case "GetRealVelocity": return "character.realVelocity";
                default: return "character.lastMotion";
            }
        }

        // The parameter an argument is for, by its name or its place
        static IParameterSymbol GodotParameter(IMethodSymbol method, SeparatedSyntaxList<ArgumentSyntax> args, ArgumentSyntax arg)
        {
            if (arg.NameColon != null) return method.Parameters.FirstOrDefault(p => p.Name == arg.NameColon.Name.Identifier.ValueText);
            int at = args.IndexOf(arg);
            return at < method.Parameters.Length ? method.Parameters[at] : null;
        }

        // `hit.GetNormal()` of a collision. A 3D one's take which of its contacts first: the collision's own is index 0
        string GodotCollisionRead(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            bool three = method.ContainingType.Name == "KinematicCollision3D";
            var of = Expression(ReceiverOf(call));
            string one = of;
            ExpressionSyntax up = null;
            foreach (var arg in call.ArgumentList.Arguments)
                if (GodotParameter(method, call.ArgumentList.Arguments, arg) is not { Type: { SpecialType: SpecialType.System_Int32 } })
                    up = arg.Expression;
                else if (!(model.GetConstantValue(arg.Expression).Value is int at && at == 0))
                    one = of + ".contacts[" + Expression(arg.Expression) + "]";
            switch (method.Name)
            {
                case "GetNormal": return one + ".normal";
                case "GetPosition": return one + ".point";
                case "GetTravel": return of + ".travel";
                case "GetRemainder": return of + ".remainder";
                case "GetCollider": return one + ".entity";
                case "GetCollisionCount": return of + ".contacts.count";
                case "GetAngle":
                    string along = up != null ? Expression(up) : three ? "float3(0.0, 1.0, 0.0)" : "float2(0.0, -1.0)";
                    return "Math.Acos(Math.Clamp(Math.Dot(" + one + ".normal, " + along + "), -1.0, 1.0))";
            }
            return RefuseAt(call, "PGC0003",
                "A simulated collision has `GetNormal()`, `GetPosition()`, `GetCollider()`, `GetTravel()`, `GetRemainder()`" + (three ? ", `GetCollisionCount()`" : "") + " and `GetAngle()`.");
        }

        // `hit == null`, `hit != null`: whether there was none, or one. Null for any other comparison
        string GodotCollisionCompare(BinaryExpressionSyntax b)
        {
            if (!IsGodotHost || IsNull(b.Left) == IsNull(b.Right)) return null;
            var value = IsNull(b.Right) ? b.Left : b.Right;
            if (!IsGodotCollision(model.GetTypeInfo(value).Type)) return null;
            return (b.IsKind(SyntaxKind.EqualsExpression) ? "!" : "") + Expression(value) + ".there";
        }

        // `hit is null`, `hit is not null`
        string GodotCollisionPattern(IsPatternExpressionSyntax pattern)
        {
            if (!IsGodotHost || !IsGodotCollision(model.GetTypeInfo(pattern.Expression).Type)) return null;
            if (pattern.Pattern is ConstantPatternSyntax none && IsNull(none.Expression))
                return "!" + Expression(pattern.Expression) + ".there";
            if (pattern.Pattern is UnaryPatternSyntax not && not.Pattern is ConstantPatternSyntax some && IsNull(some.Expression))
                return Expression(pattern.Expression) + ".there";
            return RefuseAt(pattern, "PGC0003", "Compare a simulated collision with null: `var hit = MoveAndCollide(motion); if (hit != null)`.");
        }
    }
}
