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

        // `Node3D` or `Node2D` for one of Godot's own nodes with a place (a MeshInstance3D, a Sprite2D), null for any other
        // type, and for a camera, which is where this machine's player looks from, a joint and what a headset tracks
        static string GodotPlaceOf(ITypeSymbol type)
        {
            for (var t = type; t != null && IsGodot(t); t = t.BaseType)
            {
                if (t.Name is "Camera3D" or "Camera2D" or "Joint3D" or "Joint2D" or "XRNode3D") return null;
                if (t.Name is "Node3D" or "Node2D") return t.Name;
            }
            return null;
        }

        // What to do about `mesh.GlobalPosition` where the simulation would read it, `mesh` a field of a type the match has
        // nothing of: null for any other member, and for what isn't a field's
        static string GodotPlaceAdvice(MemberAccessExpressionSyntax access, CachedModel m)
        {
            if (!(m.GetSymbolInfo(access).Symbol is IPropertySymbol member) || !IsGodot(member.ContainingType) || !(member.ContainingType.Name is "Node3D" or "Node2D")
                || !(m.GetSymbolInfo(access.Expression).Symbol is IFieldSymbol field) || IsGodotEntityNode(field.Type) || !(GodotPlaceOf(field.Type) is string place))
                return null;
            return $"A `{field.Type.Name}` field is this machine's, and the match has the place of a `{place}` one. Make `{field.Name}` a `{place}`, set to the same node in the Inspector.";
        }

        string GodotTypeName(INamedTypeSymbol type, SyntaxNode at)
        {
            if (GodotValueTypes.TryGetValue(type.Name, out var purr))
                return purr;
            if (IsGodotEntityNode(type))
                return "Entity";
            if (IsGodotCollision(type))
                return "Godot." + (type.Name == "KinematicCollision3D" ? "Collision3D" : "Collision2D");
            if (type.Name == "Key" || type.Name == "MouseButton" || IsGodotProcessEnum(type) || IsGodotCellNeighbor(type))
                return "int";
            if (IsGodotRectInt(type))
                return "Godot.Rect2i";
            if (IsGodotTileSet(type)) // (its layer: Godot.Tiles)
                return "Entity";
            if (type.Name == "PackedScene")   // (a name code instantiates says the class at its root: Godot.Prefabs)
                return "Prefab";
            if (GodotPlaceOf(type) is string place)
            {
                Report(at, "PCS0300", $"The match has a node's place and nothing else of `Godot.{type.Name}`. Use `{place}` here for its place, and keep `{type.Name}` in `[View]`, `[On<T>, Local]` or `View(() => ...)`.");
                return "int";
            }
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

            if (type == "Colors" && symbol.IsStatic && GodotNamedColor(name) is string color) // (Lowerer.Godot.Colors.cs)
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

            if (GodotRectMember(symbol, receiver) is string side) // (Godot.Tiles)
                return side;
            if (type is "CellNeighbor" or "TileSetAtlasSource" && symbol is IFieldSymbol { HasConstantValue: true } number)
                return Convert.ToInt32(number.ConstantValue, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture);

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

            if (symbol is IFieldSymbol mode && GodotProcessConstant(m, mode) is string turned)
                return turned;
            if (type == "Key" || type == "MouseButton" || type == "PathSegmentType") // (...and what `Events.WaypointReached` says of a corner)
            {
                if (symbol is IFieldSymbol f && f.HasConstantValue)
                    return Convert.ToInt32(f.ConstantValue, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture);
            }

            if (type == "Node3D" && name is "Basis" or "GlobalBasis" or "Transform" or "GlobalTransform" || type == "Transform3D" && name == "Basis")
                return Refused(m, $"Simulated code can't keep a whole `{name}`. Turn a direction with `Transform.Basis * direction`, read an axis such as `Basis.Z`, or use `Quaternion` and `Position`.");
            return Refused(m, $"`Godot.{type}.{name}` isn't supported in simulated code. Use `PurrNet.Cheetah.Math`, or move this to `[View]` or `View(() => ...)`.");
        }

        // What GD's prints log: what Godot has before the values and between them (the addon's PRINTS for GDScript). null for any other
        string GodotPrinted(InvocationExpressionSyntax call, string name)
        {
            var (before, between) = name switch
            {
                "Print" or "PrintRich" => ("", ""),
                "PrintS" => ("", " "),
                "PrintT" => ("", "\\t"),
                "PrintErr" or "PushError" => ("Error: ", ""),
                "PushWarning" => ("Warning: ", ""),
                _ => (null, null),
            };
            if (before == null)
                return null;
            var parts = new List<string>();
            if (before.Length > 0)
                parts.Add("\"" + before + "\"");
            var values = call.ArgumentList.Arguments.Select(a => Strip(a.Expression)).ToList();
            foreach (var value in values)
            {
                if (between.Length > 0 && value != values[0])
                    parts.Add("\"" + between + "\"");
                string text = Expression(value);
                bool isText = model.GetTypeInfo(value).Type?.SpecialType == SpecialType.System_String;
                parts.Add(!isText ? Logged(value, text) : values.Count == 1 && before.Length == 0 || value is InterpolatedStringExpressionSyntax ? text : Operand(value, text));
            }
            return "Debug.Log(" + (parts.Count == 0 ? "\"\"" : string.Join(" + ", parts)) + ")";
        }

        string GodotCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string type = method.ContainingType.Name;
            string name = method.Name;
            if (IsGodotSceneChange(method))
                return GodotSceneChange(call, method);
            if ((GodotCustomRead(call, method) ?? GodotRectCall(call, method)) is string tiled) // (Godot.Tiles)
                return tiled;

            if (type == "GD")
            {
                if (GodotPrinted(call, name) is string line)
                    return line;
                var args = call.ArgumentList.Arguments.Select(a => Expression(a.Expression)).ToList();
                switch (name)
                {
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

            if (type == "Color" && method.IsStatic && name == "FromHtml" && model.GetConstantValue(call.ArgumentList.Arguments[0].Expression).Value is string html && GodotTextColor(html) is string fromHtml)
                return fromHtml;
            if (type == "Vector2" && method.IsStatic && name == "FromAngle")
                return "Godot.FromAngle(" + Expression(call.ArgumentList.Arguments[0].Expression) + ")";

            if (type == "Basis" && GodotBasisTurn(call) is string looking)
                return "float3x3(" + looking + ")";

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
                            // A whole vector's is a whole number
                            case "LengthSquared" when type == "Vector2I" || type == "Vector3I": return "Godot.LengthSq(" + recv + ")";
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
                            return GodotBasisQuaternion(ma.Expression);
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

            if (GodotAddsBy(call, method) is string adds)
                return GodotUnfinishedSpawn(call, adds);

            if (name is "GetNode" or "GetNodeOrNull" && type == "Node" && method.TypeArguments.Length == 1 && method.TypeArguments[0] is INamedTypeSymbol asked && (IsIdentity(asked) || IsGodotEntityNode(asked) || IsAgent(asked) || IsPurrAnimator(asked)))
            {
                var on = ReceiverOf(call);
                string held = new string(((ArgumentFor(call, method, "path") is ExpressionSyntax path && model.GetConstantValue(path) is { HasValue: true, Value: string text } ? text : "").Split('/').Last()).Where(c => char.IsLetterOrDigit(c) || c == '_').ToArray());
                if (held == "" || char.IsDigit(held[0]))
                    held = asked.Name;
                return Refused(call, $"Simulated code can't find a node by its path. Give {(on == null || SelfEntity(on, code) ? "this class" : $"`{model.GetTypeInfo(on).Type?.Name}`")} a field for it, `[Export] public {asked.Name} {held};`, set it in the scene, and use `{(on == null ? "" : on + ".")}{held}` here.");
            }

            if (name is "GetNode" or "GetNodeOrNull" && type == "Node" && method.TypeArguments.Length == 1)
                return Refused(call, $"The match has no {method.TypeArguments[0].Name}, only nodes with a place or a simulated class. Use it in `View(() => ...)`, a `[View]` method or `_Process`.");

            if (IsUnityObject(method.ContainingType))
                return Refused(call, $"`Godot.{type}.{name}()` isn't supported in simulated code. {GodotObjectAdvice(call, method)}");
            return Refused(call, $"`Godot.{type}.{name}()` isn't supported in simulated code. Use `PurrNet.Cheetah.Math`, or move this to `[View]` or `View(() => ...)`.");
        }

        // What to write in place of a method of Godot's objects that the simulation doesn't have: a line about the node's
        // own properties, which for another node goes in a method of its class
        string GodotObjectAdvice(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (method.Name == "IsInstanceValid" && call.ArgumentList.Arguments.Count == 1 && IsIdentity(model.GetTypeInfo(call.ArgumentList.Arguments[0].Expression).Type))
                return $"Write `{call.ArgumentList.Arguments[0]} != null`.";
            var receiver = ReceiverOf(call);
            bool own = receiver is null or ThisExpressionSyntax or BaseExpressionSyntax;
            if (GodotInstead(call, method) is not string line || !own && !IsIdentity(model.GetTypeInfo(receiver).Type))
                return "Move this to `[View]` or `View(() => ...)`.";
            string there = own ? "" : $" in a method of `{model.GetTypeInfo(receiver).Type.Name}`, and call that on `{receiver}`";
            return method.Name == "EmitSignal"
                ? $"Write `{line}`{there}, raise a C# event, or send simulated code an event: `{(receiver == null ? "" : receiver + ".")}Send(new Hit());`."
                : $"Write `{line}`{there}.";
        }

        // `EmitSignalHit(3)`, which Godot writes for a script's `[Signal] delegate void HitEventHandler(int left)`: as `EmitSignal`. Null for another
        string GodotEmits(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            const string emit = "EmitSignal";
            if (!IsGodotHost || method.Name.Length <= emit.Length || !method.Name.StartsWith(emit, StringComparison.Ordinal)
                || !method.ContainingType.GetTypeMembers(method.Name.Substring(emit.Length) + "EventHandler").Any(t => t.TypeKind == TypeKind.Delegate))
                return null;
            return Refused(call, $"`{method.Name}()` isn't supported in simulated code: a signal is each machine's own. Write `View(() => {method.Name}(...));`, raise a C# event, or send simulated code an event: `Send(new Hit());`.");
        }

        // The line that does the same. LookAt's target is a place in the world, Rotate's axis is the parent's, and
        // RotateObjectLocal's and Translate's (in 3D) are the node's own. (A body has no scale in the match.)
        string GodotInstead(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            ExpressionSyntax Given(string parameter) => call.ArgumentList.Arguments.FirstOrDefault(a =>
                GodotParameter(method, call.ArgumentList.Arguments, a)?.Name == parameter && model.GetConstantValue(a.Expression) is not { HasValue: true, Value: null or false })?.Expression;
            // By a bool argument: one or the other, or both where only the game knows which
            string By(string parameter, string yes, string no) => Given(parameter) is not ExpressionSyntax given ? no
                : model.GetConstantValue(given).HasValue ? yes : $"({parameter} ? {yes} : {no})";
            string Scaled(string part) => Given("scaled") == null || GodotBodyKind(ReceiverOf(call) is ExpressionSyntax on ? model.GetTypeInfo(on).Type : code?.Identity) != ""
                ? "" : By("scaled", part, "1f") + " * ";
            switch (method.ContainingType.Name + "." + method.Name)
            {
                case "Node3D.LookAt":
                    return $"GlobalRotation = new Quaternion(Basis.LookingAt({By("useModelFront", "GlobalPosition - target", "target - GlobalPosition")}{(Given("up") != null ? ", up" : "")})).GetEuler();";
                case "Node3D.LookAtFromPosition": return "Position = position; Quaternion = new Quaternion(Basis.LookingAt(target - position));";
                case "Node3D.GlobalRotate":
                case "Node3D.Rotate": return "Quaternion = new Quaternion(axis, angle) * Quaternion;";
                case "Node3D.RotateX": return "Quaternion = new Quaternion(Vector3.Right, angle) * Quaternion;";
                case "Node3D.RotateY": return "Quaternion = new Quaternion(Vector3.Up, angle) * Quaternion;";
                case "Node3D.RotateZ": return "Quaternion = new Quaternion(Vector3.Back, angle) * Quaternion;";
                case "Node3D.RotateObjectLocal": return "Quaternion *= new Quaternion(axis, angle);";
                case "Node3D.Translate":
                case "Node3D.TranslateObjectLocal": return "Position += Transform.Basis * offset;";
                case "Node3D.GlobalTranslate":
                case "Node2D.GlobalTranslate": return "GlobalPosition += offset;";
                case "Node2D.LookAt": return "GlobalRotation = (target - GlobalPosition).Angle();";
                case "Node2D.Rotate": return "Rotation += angle;";
                case "Node2D.Translate": return "Position += offset;";
                case "Node2D.MoveLocalX": return $"Position += Vector2.Right.Rotated(Rotation) * {Scaled("Scale.X")}delta;";
                case "Node2D.MoveLocalY": return $"Position += Vector2.Down.Rotated(Rotation) * {Scaled("Scale.Y")}delta;";
                case "GodotObject.EmitSignal": return "View(() => EmitSignal(...));";
                default: return null;
            }
        }

        // The rotation of a basis made where it is used (`new Basis(axis, angle)`, `new Basis(turn)`, `Basis.LookingAt(way)`), whose
        // three columns nothing then needs. Null for any other: a kept one, or one of three axes, is its columns
        string GodotBasisTurn(ExpressionSyntax basis)
        {
            var made = Strip(basis);
            if (!(model.GetTypeInfo(made).Type is INamedTypeSymbol type) || !IsGodot(type) || type.Name != "Basis")
                return null;
            switch (made)
            {
                case BaseObjectCreationExpressionSyntax creation when creation.ArgumentList?.Arguments.Count == 1:
                    return Expression(creation.ArgumentList.Arguments[0].Expression);
                case BaseObjectCreationExpressionSyntax creation when creation.ArgumentList?.Arguments.Count == 2:
                    return "quaternion.AxisAngle(" + Expression(creation.ArgumentList.Arguments[0].Expression) + ", " + Expression(creation.ArgumentList.Arguments[1].Expression) + ")";
                case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "LookingAt", IsStatic: true } looking:
                    ExpressionSyntax up = ArgumentFor(call, looking, 1), front = looking.Parameters.Length > 2 ? ArgumentFor(call, looking, 2) : null;
                    return "Godot.LookingAt(" + Expression(ArgumentFor(call, looking, 0)) + ", " + (up == null || IsNull(up) ? "float3(0, 1, 0)" : Expression(up)) + (front == null ? "" : ", " + Expression(front)) + ")";
                case MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Identity" } } }:
                    return "quaternion.identity";
            }
            return null;
        }

        // Any basis as a rotation: one made there, a node's own, or one a field or a local has, by its columns
        string GodotBasisQuaternion(ExpressionSyntax basis) =>
            GodotBasisTurn(basis)
            ?? (GodotBasisOf(basis, out var node, out bool global) ? (global ? GodotWorldRotationExpr(node, basis) : GodotRotationExpr(node, basis)) : null)
            ?? "quaternion(" + Expression(basis) + ")";

        string GodotCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (!IsGodot(type)) return null;
            if (IsGodotGround(type)) return GodotGroundCreated(creation, type); // (Godot.Obstacles)
            if (IsGodotLayer(type)) return GodotLayerCreated(creation); // (Godot.Tiles)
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
                    return GodotColorCreated(creation, given);
                case "Rect2I":
                    return "Godot.RectIntOf(" + string.Join(", ", given) + ")";
                case "Transform3D":
                case "Transform2D":
                    return Refused(creation, GodotWholeTransform(type));
                case "Rect2":
                    return "Rect(" + string.Join(", ", given) + ")";
                case "Quaternion":
                    // `new Quaternion(Basis.LookingAt(dir))` -> Godot.LookingAt(dir, up)
                    if (args.Count == 1 && model.GetTypeInfo(args[0].Expression).Type is INamedTypeSymbol b && b.Name == "Basis" && IsGodot(b))
                        return GodotBasisQuaternion(args[0].Expression);
                    // `new Quaternion(Vector3.Up, normal)`: the turn that takes the one to the other
                    if (args.Count == 2 && model.GetTypeInfo(args[1].Expression).Type?.Name == "Vector3")
                        return "Godot.Arc(" + given[0] + ", " + given[1] + ")";
                    if (args.Count == 2)
                        return "quaternion.AxisAngle(" + given[0] + ", " + given[1] + ")";
                    if (args.Count == 4)
                        return "quaternion(" + string.Join(", ", given) + ")";
                    return "quaternion.identity";
                case "Basis":
                    if (GodotBasisTurn(creation) is string turn)
                        return "float3x3(" + turn + ")";
                    return "float3x3(" + string.Join(", ", given) + ")";
            }
            return null;
        }
    }
}
