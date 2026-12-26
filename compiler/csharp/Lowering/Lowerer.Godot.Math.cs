// Godot 4 .NET math, vector, quaternion, basis, color, Mathf, and GD.* lowering to deterministic Purr IEEE math.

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
        static readonly Dictionary<string, string> GodotValueTypes = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Vector2"] = "float2",
            ["Vector3"] = "float3",
            ["Vector4"] = "float4",
            ["Vector2I"] = "int2",
            ["Vector3I"] = "int3",
            ["Quaternion"] = "quaternion",
            ["Color"] = "Color",
            ["Rect2"] = "Rect",
            ["Transform3D"] = "float4x4",
            ["Basis"] = "float3x3",
        };

        static readonly Dictionary<string, string> GodotNamedColors = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["White"] = "Color(1, 1, 1, 1)",
            ["Black"] = "Color(0, 0, 0, 1)",
            ["Red"] = "Color(1, 0, 0, 1)",
            ["Green"] = "Color(0, 1, 0, 1)",
            ["Blue"] = "Color(0, 0, 1, 1)",
            ["Yellow"] = "Color(1, 1, 0, 1)",
            ["Cyan"] = "Color(0, 1, 1, 1)",
            ["Magenta"] = "Color(1, 0, 1, 1)",
            ["Gray"] = "Color(0.5, 0.5, 0.5, 1)",
            ["Transparent"] = "Color(0, 0, 0, 0)",
        };

        static readonly Dictionary<string, string[]> GodotVectorDirs3 = new Dictionary<string, string[]>(StringComparer.Ordinal)
        {
            ["Zero"] = new[] { "0", "0", "0" },
            ["One"] = new[] { "1", "1", "1" },
            ["Up"] = new[] { "0", "1", "0" },
            ["Down"] = new[] { "0", "-1", "0" },
            ["Left"] = new[] { "-1", "0", "0" },
            ["Right"] = new[] { "1", "0", "0" },
            ["Forward"] = new[] { "0", "0", "-1" },
            ["Back"] = new[] { "0", "0", "1" },
        };

        static readonly Dictionary<string, string[]> GodotVectorDirs2 = new Dictionary<string, string[]>(StringComparer.Ordinal)
        {
            ["Zero"] = new[] { "0", "0" },
            ["One"] = new[] { "1", "1" },
            ["Up"] = new[] { "0", "-1" },
            ["Down"] = new[] { "0", "1" },
            ["Left"] = new[] { "-1", "0" },
            ["Right"] = new[] { "1", "0" },
        };

        string GodotTypeName(INamedTypeSymbol type, SyntaxNode at)
        {
            if (GodotValueTypes.TryGetValue(type.Name, out var purr))
                return purr;
            if (IsGodotEntityNode(type))
                return "Entity";
            if (IsGodotCollision(type))
                return "Godot." + (type.Name == "KinematicCollision3D" ? "Collision3D" : "Collision2D");
            if (type.Name == "Key" || type.Name == "MouseButton")
                return "int";
            if (type.Name == "PackedScene")
                return "int";
            Report(at, "PCS0300",
                $"`Godot.{type.Name}` isn't supported in simulated code. Use simulated types here, and keep Godot objects in `[View]`, `[On<T>, Local]` or `View(() => ...)`.");
            return "int";
        }

        string GodotMember(ExpressionSyntax m, ISymbol symbol, string bound = null)
        {
            var owner = symbol.ContainingType;
            string type = owner.Name;
            string name = symbol.Name;
            string receiver() => bound ?? Expression(((MemberAccessExpressionSyntax)m).Expression);

            if (type == "Time" && symbol.IsStatic)
                return RefuseAt(m, "PCS0588",
                    $"`Godot.Time.{name}` differs between machines. Use `Match.DeltaTime`, `Match.Time` or `Match.Tick`.");

            if (type == "Colors" && symbol.IsStatic && GodotNamedColors.TryGetValue(name, out var color))
                return color;

            if (type == "Mathf" && symbol.IsStatic)
            {
                switch (name)
                {
                    case "Pi": return "3.1415927";
                    case "Tau": return "6.2831855";
                    case "Inf": return Infinity(m, "Mathf.Inf", false);
                }
            }

            if (type is "Vector2" or "Vector2I")
            {
                string pt = type == "Vector2" ? "float2" : "int2";
                if (symbol.IsStatic && GodotVectorDirs2.TryGetValue(name, out var parts))
                    return pt + "(" + string.Join(", ", parts) + ")";
                if (!symbol.IsStatic && name is "X" or "Y")
                    return receiver() + "." + char.ToLowerInvariant(name[0]);
            }
            if (type is "Vector3" or "Vector3I")
            {
                string pt = type == "Vector3" ? "float3" : "int3";
                if (symbol.IsStatic && GodotVectorDirs3.TryGetValue(name, out var parts))
                    return pt + "(" + string.Join(", ", parts) + ")";
                if (!symbol.IsStatic && name is "X" or "Y" or "Z")
                    return receiver() + "." + char.ToLowerInvariant(name[0]);
            }
            if (type == "Vector4")
            {
                if (symbol.IsStatic && name == "Zero") return "float4(0, 0, 0, 0)";
                if (symbol.IsStatic && name == "One") return "float4(1, 1, 1, 1)";
                if (!symbol.IsStatic && name is "X" or "Y" or "Z" or "W")
                    return receiver() + "." + char.ToLowerInvariant(name[0]);
            }
            if (type == "Quaternion")
            {
                if (symbol.IsStatic && name == "Identity") return "quaternion.identity";
                if (!symbol.IsStatic && name is "X" or "Y" or "Z" or "W")
                    return receiver() + ".value." + char.ToLowerInvariant(name[0]);
            }
            if (type == "Color" && !symbol.IsStatic && name is "R" or "G" or "B" or "A")
                return receiver() + "." + char.ToLowerInvariant(name[0]);

            if (type == "Rect2" && !symbol.IsStatic)
            {
                switch (name)
                {
                    case "Position": return receiver() + ".position";
                    case "Size": return receiver() + ".size";
                    case "End": return "(" + receiver() + ".position + " + receiver() + ".size)";
                }
            }

            if (type == "Basis" && !symbol.IsStatic && name is "X" or "Y" or "Z")
            {
                if (m is MemberAccessExpressionSyntax ma && GodotBasisAxis(ma.Expression, name) is string axis)
                    return axis;
                string col = name == "X" ? "c0" : name == "Y" ? "c1" : "c2";
                return receiver() + "." + col;
            }

            if (type == "Basis" && symbol.IsStatic && name == "Identity")
                return "float3x3(float3(1, 0, 0), float3(0, 1, 0), float3(0, 0, 1))";

            if (type == "Dictionary" && IsGodotCollections(symbol.ContainingType) && !symbol.IsStatic && name == "Count")
                return "(" + receiver() + "_found ? 1 : 0)";

            if (type == "Array" && IsGodotCollections(symbol.ContainingType) && !symbol.IsStatic && name == "Count")
                return receiver() + ".count";

            if (type == "Key" || type == "MouseButton")
            {
                if (symbol is IFieldSymbol f && f.HasConstantValue)
                    return Convert.ToInt32(f.ConstantValue, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture);
            }

            if (type == "Node3D" && name is "Basis" or "GlobalBasis" or "Transform" or "GlobalTransform" || type == "Transform3D" && name == "Basis")
                return Refused(m, $"Simulated code can't keep a whole `{name}`. Turn a direction with `Transform.Basis * direction`, read an axis such as `Basis.Z`, or use `Quaternion` and `Position`.");
            return Refused(m, $"`Godot.{type}.{name}` isn't supported in simulated code. Use `PurrNet.Cheetah.Math`, or move this to `[View]` or `View(() => ...)`.");
        }

        string GodotCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string type = method.ContainingType.Name;
            string name = method.Name;
            if (IsGodotSceneChange(method))
                return GodotSceneChange(call, method);

            if (type == "GD")
            {
                var args = call.ArgumentList.Arguments.Select(a => Expression(a.Expression)).ToList();
                switch (name)
                {
                    case "Print":
                        return "Debug.Log(" + string.Join(" + ", args) + ")";
                    case "Randf":
                        return "Random.NextFloat()";
                    case "Randi":
                        return "Random.NextInt()";
                    case "Hash" when args.Count == 1 && GodotHashes(model.GetTypeInfo(call.ArgumentList.Arguments[0].Expression).Type): // (Lowerer.Hashes.cs)
                        return "Godot.Hash(" + args[0] + ")";
                    case "Hash":
                        return Refused(call, "`GD.Hash` can't take this in simulated code. Hash an `int`, a `float`, a `bool`, a vector, a `Quaternion` or a `Color`: `GD.Hash(cell)`.");
                    case "RandRange" when args.Count == 2:
                        return method.ReturnType.SpecialType == SpecialType.System_Int32
                            ? "Godot.RandRangeInt(" + args[0] + ", " + args[1] + ")" // Both ends included
                            : "Random.NextFloat(float(" + args[0] + "), float(" + args[1] + "))";
                }
                return Refused(call, $"`GD.{name}` isn't supported in simulated code. Use `GD.Print`, `GD.Randf`, `GD.Randi`, `GD.RandRange` or `GD.Hash`, or wrap it in `View(() => ...)`.");
            }

            if (type == "Dictionary" && IsGodotCollections(method.ContainingType) && !method.IsStatic
                && name == "ContainsKey" && call.ArgumentList.Arguments.Count == 1
                && model.GetConstantValue(call.ArgumentList.Arguments[0].Expression).Value is string ckey
                && ckey is "position" or "normal" or "collider")
            {
                return Strip(ReceiverOf(call)) + "_found";
            }

            if (type == "Variant"
                && name is "AsVector3" or "AsVector2" or "AsGodotObject" or "As"
                && ReceiverOf(call) is ElementAccessExpressionSyntax el && el.ArgumentList.Arguments.Count == 1
                && model.GetTypeInfo(Strip(el.Expression)).Type is ITypeSymbol dictType
                && IsGodotCollections(dictType) && dictType.Name == "Dictionary"
                && model.GetConstantValue(el.ArgumentList.Arguments[0].Expression).Value is string key)
            {
                var target = Strip(el.Expression);
                bool fromOverlap = false;
                if (target is ElementAccessExpressionSyntax arrEl)
                {
                    var arrSym = model.GetSymbolInfo(Strip(arrEl.Expression)).Symbol;
                    fromOverlap = arrSym != null && godotOverlapLists.Contains(arrSym);
                }
                else if (model.GetSymbolInfo(target).Symbol is ILocalSymbol itemSym
                    && itemSym.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax fe)
                {
                    var colSym = model.GetSymbolInfo(Strip(fe.Expression)).Symbol;
                    fromOverlap = colSym != null && godotOverlapLists.Contains(colSym);
                }
                if (fromOverlap && key == "collider")
                    return Expression(target);
                string hitVar = target.ToString();
                if (key == "position") return hitVar + ".point";
                if (key == "normal") return hitVar + ".normal";
                if (key == "collider") return hitVar + ".entity";
            }

            if (type == "Input")
                return GodotInputCall(call, method);

            if (type == "Time")
                return RefuseAt(call, "PCS0588",
                    $"`Godot.Time.{name}()` differs between machines. Use `Match.DeltaTime`, `Match.Time` or `Match.Tick`.");

            if (type == "Mathf")
            {
                var args = call.ArgumentList.Arguments.Select(a => Expression(a.Expression)).ToList();
                string all = string.Join(", ", args);
                switch (name)
                {
                    case "Sin": return "Math.Sin(" + all + ")";
                    case "Cos": return "Math.Cos(" + all + ")";
                    case "Tan": return "Math.Tan(" + all + ")";
                    case "Asin": return "Math.Asin(" + all + ")";
                    case "Acos": return "Math.Acos(" + all + ")";
                    case "Atan": return "Math.Atan(" + all + ")";
                    case "Atan2": return "Math.Atan2(" + all + ")";
                    case "Sqrt": return "Math.Sqrt(" + all + ")";
                    case "Pow": return "Math.Pow(" + all + ")";
                    case "Exp": return "Math.Exp(" + all + ")";
                    case "Log": return "Math.Log(" + all + ")";
                    case "Abs": return "Math.Abs(" + all + ")";
                    case "Sign": return "Math.Sign(" + all + ")";
                    case "Floor": return "Math.Floor(" + all + ")";
                    case "FloorToInt": return "int(Math.Floor(" + all + "))";
                    case "Ceil": return "Math.Ceil(" + all + ")";
                    case "CeilToInt": return "int(Math.Ceil(" + all + "))";
                    case "Round": return "Math.Round(" + all + ")";
                    case "RoundToInt": return "int(Math.Round(" + all + "))";
                    case "Min": return "Math.Min(" + all + ")";
                    case "Max": return "Math.Max(" + all + ")";
                    case "Clamp": return "Math.Clamp(" + all + ")";
                    case "Lerp": return "Math.Lerp(" + all + ")";
                    case "DegToRad": return "(" + Operand(call.ArgumentList.Arguments[0].Expression, args[0]) + " * 0.017453292)";
                    case "RadToDeg": return "(" + Operand(call.ArgumentList.Arguments[0].Expression, args[0]) + " * 57.29578)";
                    case "MoveToward": return Unity("UnityMathfMoveTowards") + "(" + all + ")";
                }
                if (GodotMathfSum(name, method.ReturnType.SpecialType == SpecialType.System_Int32, all) is string sum)
                    return sum;
                return Refused(call, $"`Godot.Mathf.{name}` isn't supported in simulated code. Use `PurrNet.Cheetah.Math` or write your own helper.");
            }

            if (type == "Vector2" && method.IsStatic && name == "FromAngle")
                return "Godot.FromAngle(" + Expression(call.ArgumentList.Arguments[0].Expression) + ")";

            if (type == "Basis" && method.IsStatic && name == "LookingAt")
            {
                var args = call.ArgumentList.Arguments.Select(a => Expression(a.Expression)).ToList();
                string dir = args[0];
                string up = args.Count >= 2 ? args[1] : "float3(0, 1, 0)";
                return "Godot.LookingAt(" + dir + ", " + up + ")";
            }

            if (!method.IsStatic && call.Expression is MemberAccessExpressionSyntax ma)
            {
                string recv = Expression(ma.Expression);
                var args = call.ArgumentList.Arguments.Select(a => Expression(a.Expression)).ToList();
                switch (type)
                {
                    case "Vector2":
                    case "Vector3":
                    case "Vector4":
                    case "Vector2I":
                    case "Vector3I":
                        switch (name)
                        {
                            case "Length": return "Math.Length(" + recv + ")";
                            case "LengthSquared": return "Math.LengthSq(" + recv + ")";
                            case "Normalized": return "Math.Normalize(" + recv + ")";
                            case "Dot": return "Math.Dot(" + recv + ", " + args[0] + ")";
                            case "Bounce": return "Math.Reflect(" + recv + ", " + args[0] + ")";
                            case "Cross" when type == "Vector3": return "Math.Cross(" + recv + ", " + args[0] + ")";
                            case "DistanceTo": return "Math.Distance(" + recv + ", " + args[0] + ")";
                            case "DistanceSquaredTo": return "Math.LengthSq(" + Operand(ma.Expression, recv) + " - " + Operand(call.ArgumentList.Arguments[0].Expression, args[0]) + ")";
                            case "Lerp": return "Math.Lerp(" + recv + ", " + args[0] + ", " + args[1] + ")";
                            case "Clamp": return "Math.Clamp(" + recv + ", " + args[0] + ", " + args[1] + ")";
                            case "Abs": return "Math.Abs(" + recv + ")";
                            case "Sign": return "Math.Sign(" + recv + ")";
                            case "MoveToward" when type == "Vector2" || type == "Vector3":
                                return "Godot.MoveToward(" + recv + ", " + args[0] + ", " + args[1] + ")";
                            case "Rotated" when type == "Vector2":
                                return "Godot.Rotated(" + recv + ", " + args[0] + ")";
                            case "Rotated" when type == "Vector3":
                                return "Math.Rotate(quaternion.AxisAngle(" + args[0] + ", " + args[1] + "), " + recv + ")";
                        }
                        if ((type == "Vector2" || type == "Vector3") && GodotVectorSum(call, type, name, ma.Expression, recv, args) is string sum)
                            return sum;
                        break;
                    case "Quaternion":
                        switch (name)
                        {
                            case "Normalized": return "Math.Normalize(" + recv + ")";
                            case "Inverse": return "Math.Inverse(" + recv + ")";
                            case "Dot": return "Math.Dot(" + recv + ".value, " + args[0] + ".value)";
                            case "Slerp": return "Math.Slerp(" + recv + ", " + args[0] + ", " + args[1] + ")";
                            case "GetEuler" when args.Count == 0: return "Godot.Euler(" + recv + ", 0.000001)"; // As near straight up as GodotSharp takes for it: a node's is the engine's
                        }
                        break;
                    case "Color":
                        if (name == "Lerp")
                            return "Color(Math.Lerp(" + recv + ".r, " + args[0] + ".r, " + args[1] + "), Math.Lerp(" + recv + ".g, " + args[0] + ".g, " + args[1] + "), Math.Lerp(" + recv + ".b, " + args[0] + ".b, " + args[1] + "), Math.Lerp(" + recv + ".a, " + args[0] + ".a, " + args[1] + "))";
                        break;
                    case "Basis":
                        if (name == "GetRotationQuaternion")
                            return recv;
                        break;
                    case "Rect2":
                        if (name == "GetCenter")
                            return "(" + recv + ".position + " + recv + ".size * 0.5)";
                        break;
                }
            }
            if (type == "Quaternion" && method.IsStatic && name == "FromEuler")
            {
                var args = call.ArgumentList.Arguments.Select(a => Expression(a.Expression)).ToList();
                return "quaternion.Euler(" + args[0] + ")";
            }

            if ((type == "PhysicsDirectSpaceState2D" || type == "PhysicsDirectSpaceState3D") && name == "CastMotion")
                return Refused(call, "Store the result first: `var cast = space.CastMotion(query);`. Then read its fraction, `cast[0]`, on the next line.");
            if ((type == "PhysicsDirectSpaceState2D" || type == "PhysicsDirectSpaceState3D") && (name == "IntersectRay" || name == "IntersectShape"))
                return Refused(call, $"Store the result first: `var hits = space.{name}(query);`. Then read `.Count`, `[\"position\"]` or `[\"collider\"]` on the next line.");

            if (name == "AddSibling" || name == "AddChild")
                return GodotUnfinishedSpawn(call, name);

            return Refused(call, $"`Godot.{type}.{name}()` isn't supported in simulated code. Use `PurrNet.Cheetah.Math`, or move this to `[View]` or `View(() => ...)`.");
        }

        string GodotCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (!IsGodot(type)) return null;
            var args = creation.ArgumentList?.Arguments ?? default;
            var given = args.Select(a => Expression(a.Expression)).ToList();
            switch (type.Name)
            {
                case "Vector2":
                case "Vector3":
                case "Vector4":
                case "Vector2I":
                case "Vector3I":
                    return GodotValueTypes[type.Name] + "(" + string.Join(", ", given) + ")";
                case "Color":
                    if (given.Count == 3) given.Add("1");
                    return "Color(" + string.Join(", ", given) + ")";
                case "Rect2":
                    if (given.Count == 2)
                        return "Rect(" + given[0] + ".x, " + given[0] + ".y, " + given[1] + ".x, " + given[1] + ".y)";
                    return "Rect(" + string.Join(", ", given) + ")";
                case "Quaternion":
                    // `new Quaternion(Basis.LookingAt(dir))` -> Godot.LookingAt(dir, up)
                    if (args.Count == 1 && model.GetTypeInfo(args[0].Expression).Type is INamedTypeSymbol b && b.Name == "Basis" && IsGodot(b))
                        return given[0];
                    if (args.Count == 2)
                        return "quaternion.AxisAngle(" + given[0] + ", " + given[1] + ")";
                    if (args.Count == 4)
                        return "quaternion(" + string.Join(", ", given) + ")";
                    return "quaternion.identity";
                case "Basis":
                    if (args.Count == 1)
                        return given[0];
                    return "float3x3(" + string.Join(", ", given) + ")";
            }
            return null;
        }
    }
}
