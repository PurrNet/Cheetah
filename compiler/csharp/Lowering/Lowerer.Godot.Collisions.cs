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
            "TestMove",
        };

        static bool IsGodotCollision(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name is "KinematicCollision3D" or "KinematicCollision2D" && IsGodot(n);

        static bool IsGodotCollides(IMethodSymbol method) => IsGodot(method.ContainingType) && GodotCollides.Contains(method.Name);

        // `MoveAndCollide(motion, true)`: a test, which moves nothing
        static bool GodotTests(IMethodSymbol method, InvocationExpressionSyntax call, SemanticModel model) =>
            method.Name == "TestMove" || method.Name == "MoveAndCollide" && call.ArgumentList.Arguments.Any(a =>
                GodotParameter(method, call.ArgumentList.Arguments, a)?.Name == "testOnly" && model.GetConstantValue(a.Expression).Value is true);

        // A body that can be asked what a move of it would meet: any but an Area, which nothing stops
        static bool GodotTestable(ITypeSymbol type) =>
            GodotBodyKind(type) is "Dynamic3D" or "Kinematic3D" or "Character3D" or "Dynamic2D" or "Kinematic2D" or "Character2D";

        void GodotLearnCollides(Facts f, InvocationExpressionSyntax call, IMethodSymbol method, bool self, ITypeSymbol nodeType)
        {
            if (!self) return;
            if (GodotTests(method, call, f.Model) && GodotTestable(nodeType))
            {
                bool flat = IsGodot2DBody(nodeType);
                if (flat)
                {
                    f.GodotBody2D = Max(f.GodotBody2D, Access.Read);
                    Raise(ref f.Physics2D, Access.Read);
                }
                else
                {
                    f.GodotBody3D = Max(f.GodotBody3D, Access.Read);
                    Raise(ref f.Physics, Access.Read);
                }
                if (IsGodotCharacter2D(nodeType)) f.GodotChar2D = Max(f.GodotChar2D, Access.Read);
                else if (IsGodotCharacter3D(nodeType)) f.GodotChar3D = Max(f.GodotChar3D, Access.Read);
                else
                {
                    f.World = Max(f.World, Access.Read);
                    f.Entity = true;
                }
                if (method.Name == "MoveAndCollide" && GodotBodyKind(nodeType).StartsWith("Character", StringComparison.Ordinal)) f.Time = true;
                return;
            }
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
            if (self && GodotTests(method, call, model) && GodotTestable(nodeType))
                return GodotTestCall(call, method, nodeType);
            if (method.Name == "TestMove")
                return RefuseAt(call, "PGC0003", "`TestMove()` can only be called on this entity's own simulated body.");
            if (self && method.Name == "MoveAndCollide" && GodotTestable(nodeType) && !GodotBodyKind(nodeType).StartsWith("Character", StringComparison.Ordinal))
                return RefuseAt(call, "PGC0003", "`MoveAndCollide` moves a CharacterBody only. On another body, use it as a test: `MoveAndCollide(motion, testOnly: true)`.");
            bool three = self && IsGodotCharacter3D(nodeType);
            if (!three && !(self && IsGodotCharacter2D(nodeType)))
                return RefuseAt(call, "PGC0003",
                    $"`{method.Name}()` can only be called on this entity's own `SimulatedCharacterBody3D` or `SimulatedCharacterBody2D`.");
            var args = call.ArgumentList.Arguments;
            string most = "";
            if (method.Name == "MoveAndCollide" && !GodotCollidesArguments(call, method, three, out most))
                return "default";
            switch (method.Name)
            {
                case "MoveAndCollide":
                    return "Godot.MoveAndCollide(" + (three ? code.PhysicsName : code.Physics2DName) + ", body, character, "
                        + GodotArgument(call, method, "motion") + ", " + code.TimeName + ".dt" + most + ")";
                case "GetSlideCollisionCount": return "character.slid.count";
                case "GetSlideCollision": return "character.slid[" + Expression(args[0].Expression) + "]";
                case "GetLastSlideCollision": return "Godot.LastSlid(character.slid)";
                case "GetRealVelocity": return "character.realVelocity";
                default: return "character.lastMotion";
            }
        }

        string GodotArgument(InvocationExpressionSyntax call, IMethodSymbol method, string name) =>
            Expression(call.ArgumentList.Arguments.First(a => GodotParameter(method, call.ArgumentList.Arguments, a)?.Name == name).Expression);

        // MoveAndCollide's arguments but its motion and whether it only tests: how many contacts it keeps, as `, 4`. False
        // where one isn't carried, which is said
        bool GodotCollidesArguments(InvocationExpressionSyntax call, IMethodSymbol method, bool three, out string most)
        {
            most = "";
            var args = call.ArgumentList.Arguments;
            bool ok = true;
            foreach (var arg in args.Where(a => GodotParameter(method, args, a)?.Name != "motion"))
                switch (GodotParameter(method, args, arg)?.Name, model.GetConstantValue(arg.Expression).Value)
                {
                    case ("maxCollisions", _): most = ", " + Expression(arg.Expression); break; // How many contacts it keeps
                    case ("testOnly", bool _): break;
                    case ("recoveryAsCollision", false): break;
                    case ("safeMargin", float margin) when margin == (three ? 0.001f : 0.08f): break;
                    default:
                        RefuseAt(arg, "PGC0003", "In simulated code `MoveAndCollide` uses the body's Safe Margin. Give it the motion, `testOnly: true` to only test it"
                            + (three ? ", and how many contacts to keep: `MoveAndCollide(motion, maxCollisions: 4)`." : "."));
                        ok = false;
                        break;
                }
            return ok;
        }

        // `TestMove(GlobalTransform, motion)` and `MoveAndCollide(motion, true)` (packages/godot: a character's in
        // character3d.purr and character2d.purr, any other body's in tests.purr)
        string GodotTestCall(InvocationExpressionSyntax call, IMethodSymbol method, ITypeSymbol nodeType)
        {
            bool flat = IsGodot2DBody(nodeType);
            bool character = IsGodotCharacter2D(nodeType) || IsGodotCharacter3D(nodeType);
            string of = "(" + (flat ? code.Physics2DName : code.PhysicsName) + ", "
                + (character ? "body, character" : TheWorld(call) + ", " + OwnEntity(call) + ", body") + ", ";
            if (method.Name == "MoveAndCollide")
                return GodotCollidesArguments(call, method, !flat, out string most)
                    ? "Godot.TestAndCollide" + of + GodotArgument(call, method, "motion") + (character ? ", " + code.TimeName + ".dt" : "") + most + ")"
                    : "default";
            var args = call.ArgumentList.Arguments;
            foreach (var arg in args)
                if (GodotParameter(method, args, arg)?.Name is not ("from" or "motion"))
                    return RefuseAt(arg, "PGC0003", "`TestMove` takes where the body starts and the motion in simulated code: `TestMove(GlobalTransform, motion)`. For what it would meet, use `MoveAndCollide(motion, testOnly: true)`.");
            var from = args.First(a => GodotParameter(method, args, a)?.Name == "from").Expression;
            if (!GodotPlaces(from))
                return RefuseAt(from, "PGC0003", "Write where `TestMove` starts as `GlobalTransform`, `GlobalTransform.Translated(offset)` or `new "
                    + (flat ? "Transform2D(angle, position)`." : "Transform3D(Basis.Identity, position)`."));
            var (at, turn) = GodotTransformParts(from, flat);
            return "Godot.TestMove" + of + at + ", " + turn + ", " + GodotArgument(call, method, "motion") + ")";
        }

        // Whether GodotTransformParts reads the transform's place and turn out of an expression
        bool GodotPlaces(ExpressionSyntax expr)
        {
            var s = Strip(expr);
            var symbol = model.GetSymbolInfo(s).Symbol;
            if (symbol != null && godotTransformVars.ContainsKey(symbol)) return true;
            if (GodotTranslated(s) is InvocationExpressionSyntax moved) return GodotPlaces(ReceiverOf(moved));
            return symbol is IPropertySymbol { Name: "GlobalTransform" } own && IsGodot(own.ContainingType) && SelfEntity((s as MemberAccessExpressionSyntax)?.Expression, code)
                || s is ObjectCreationExpressionSyntax { ArgumentList: { Arguments: { Count: 2 } } };
        }

        // `transform.Translated(by)`, null for any other
        InvocationExpressionSyntax GodotTranslated(ExpressionSyntax expr) =>
            expr is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "Translated" } method
            && method.ContainingType.Name is "Transform3D" or "Transform2D" && IsGodot(method.ContainingType) ? call : null;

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
