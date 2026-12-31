// `GetHashCode()` and Unity.Mathematics' `math.hash`: the numbers Unity and .NET give, worked out by the match's own
// code, the same on every machine. Unity's sums are one in every version from 6000.0 to 7000.0, and .NET's of a number
// are Mono's and CoreCLR's alike: 0 and -0 are one number, and so is every NaN. Godot's C# hashes a vector by a seed
// it draws as the game starts, so there it's `Godot.Hash` (packages/godot/math.purr).

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Unity.Mathematics' math.hash: each part's bits times its own number, added to one more
        static readonly Dictionary<string, (uint[] Times, uint Plus)> MathHashes = new Dictionary<string, (uint[], uint)>(StringComparer.Ordinal)
        {
            ["float2"] = (new[] { 4198118021u, 2908068253u }, 3705492289u),
            ["float3"] = (new[] { 2601761069u, 1254033427u, 2248573027u }, 3612677113u),
            ["float4"] = (new[] { 3868600063u, 3170963179u, 2632835537u, 1136528209u }, 2944626401u),
            ["int2"] = (new[] { 2209710647u, 2201894441u }, 2849577407u),
            ["int3"] = (new[] { 1283419601u, 1210229737u, 2864955997u }, 3525118277u),
            ["int4"] = (new[] { 1845824257u, 1963973621u, 2134758553u, 1391111867u }, 1167706003u),
        };

        static bool HasMathHash(string type) => type == "quaternion" || MathHashes.ContainsKey(type);

        // math.hash of `value`, as the int of the same 32 bits
        string MathHash(string type, string value)
        {
            if (type == "quaternion")
                return MathHash("float4", value + ".value");
            var (times, plus) = MathHashes[type];
            bool whole = type.StartsWith("int", StringComparison.Ordinal);
            var parts = times.Select((by, i) => (whole ? "value." + "xyzw"[i] : "Math.AsInt(value." + "xyzw"[i] + ")") + " * " + unchecked((int)by));
            string name = "UnityMathHashOf" + char.ToUpperInvariant(type[0]) + type.Substring(1);
            return Use(name,
                "// Unity.Mathematics' math.hash of " + (whole ? "an " : "a ") + type + ", as an int of the same bits.\n" +
                "int " + name + "(" + type + " value)\n" +
                "{\n" +
                "    return " + string.Join(" + ", parts) + " + " + unchecked((int)plus) + ";\n" +
                "}\n") + "(" + value + ")";
        }

        bool IsMathHash(ExpressionSyntax e) =>
            e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "hash" } method
                && method.ContainingType?.Name == "math" && IsMathematics(method.ContainingType);

        // `math.hash(cell)` where it is no `(int)math.hash(cell)`: a uint, which the simulation has as a long from 0 to
        // 4294967295 for as long as the sum around it stays in those.
        string MathHashCall(InvocationExpressionSyntax call, IMethodSymbol method, string value)
        {
            string type = method.Parameters[0].Type.Name;
            if (!HasMathHash(type))
                return Refused(call, $"`math.hash` of a `{type}` has no simulated version. Use `PurrNet.Cheetah.Math.Hash`, or hash its parts.");
            if (!StaysWhole(call))
                return Refused(call, "`math.hash` gives a `uint`, which simulated code can't keep. Cast it where it's made: `" + $"(int){call}" + "`.");
            return "(long(" + MathHash(type, value) + ") & 4294967295)";
        }

        bool StaysWhole(ExpressionSyntax e)
        {
            while (true)
            {
                var type = model.GetTypeInfo(e);
                if (type.Type?.SpecialType != SpecialType.System_UInt32 || e.Parent is CastExpressionSyntax)
                    return true;
                switch (e.Parent)
                {
                    case ParenthesizedExpressionSyntax held:
                        e = held;
                        continue;
                    case BinaryExpressionSyntax sum:
                        switch (sum.Kind())
                        {
                            case SyntaxKind.AddExpression: case SyntaxKind.SubtractExpression: case SyntaxKind.MultiplyExpression: case SyntaxKind.LeftShiftExpression:
                                // (with an int beside it C# makes the sum a long, which holds it)
                                if (model.GetTypeInfo(sum).Type?.SpecialType == SpecialType.System_UInt32)
                                    return false;
                                break;
                        }
                        e = sum;
                        continue;
                }
                return type.ConvertedType != null && type.ConvertedType.SpecialType != SpecialType.System_UInt32;
            }
        }

        // `(int)math.hash(cell)` and `(int)(math.hash(cell) % 6)`. Null for any other cast
        string MathHashCast(CastExpressionSyntax cast, ITypeSymbol from, ITypeSymbol to)
        {
            if (from?.SpecialType != SpecialType.System_UInt32 || to == null || !cast.Expression.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Any(IsMathHash))
                return null;
            var held = Strip(cast.Expression);
            if (to.SpecialType == SpecialType.System_Int32 && IsMathHash(held))
            {
                var call = (InvocationExpressionSyntax)held;
                string type = ((IMethodSymbol)model.GetSymbolInfo(call).Symbol).Parameters[0].Type.Name;
                if (HasMathHash(type))
                    return MathHash(type, Expression(call.ArgumentList.Arguments[0].Expression));
            }
            return TypeName(to, cast) + "(" + Expression(cast.Expression) + ")";
        }

        // `value.GetHashCode()`, and `GetHashCode()` in a struct that has its own. Null where it is something else's: a scene's, a player's.
        string HashCodeCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var access = call.Expression as MemberAccessExpressionSyntax;
            if (method.Name != "GetHashCode" || method.IsStatic || method.Parameters.Length > 0
                || !((access != null ? model.GetTypeInfo(access.Expression).Type : call.Expression is IdentifierNameSyntax ? method.ContainingType : null) is INamedTypeSymbol type))
                return null;
            string on() => Expression(access.Expression);
            if (type.TypeKind == TypeKind.Enum)
                return "int(" + on() + ")";
            switch (type.SpecialType)
            {
                case SpecialType.System_Int32: return on();
                case SpecialType.System_Byte: return "int(" + on() + ")";
                case SpecialType.System_Boolean: return "(" + on() + " ? 1 : 0)";
                case SpecialType.System_Char: return HashHelper("Char") + "(" + on() + ")";
                case SpecialType.System_Int64: return HashHelper("Long") + "(" + on() + ")";
                case SpecialType.System_Single: return HashHelper("Float") + "(" + on() + ")";
                case SpecialType.System_Double:
                    return Refused(call, $"`double.GetHashCode` has no simulated version. Use `PurrNet.Cheetah.Math.Hash({access.Expression})`, which is the same on every machine.");
                case SpecialType.System_String:
                    return Refused(call, "`string.GetHashCode` can give another number each time the game starts. Compare the text itself, or use it as a dictionary's key.");
            }
            if (IsUnity(type))
            {
                switch (type.Name)
                {
                    case "Vector2": case "Vector3": case "Vector4": case "Quaternion": case "Color": case "Vector2Int": case "Vector3Int":
                        return HashHelper(type.Name) + "(" + on() + ")";
                }
                return null;
            }
            if (IsMathematics(type))
                return HasMathHash(type.Name) ? MathHash(type.Name, on())
                    : Refused(call, $"`{type.Name}.GetHashCode` has no simulated version. Use `PurrNet.Cheetah.Math.Hash`, or hash its parts.");
            if (IsGodot(type) && GodotHashes(type))
                return "Godot.Hash(" + on() + ")";
            if ((type.TypeKind == TypeKind.Struct || IsDataClass(type)) && type.Locations.Any(l => l.IsInSource) && !IsGenerated(method) && !type.IsTupleType)
                return Refused(call, $"Simulated code can't call `{type.Name}.GetHashCode`. Put its sum in a method with another name, like `int Hash()`, and call that.");
            return null;
        }

        // What packages/godot's `Godot.Hash` takes
        static bool GodotHashes(ITypeSymbol type) =>
            type?.SpecialType is SpecialType.System_Int32 or SpecialType.System_Single or SpecialType.System_Boolean
                || type is INamedTypeSymbol { Name: "Vector2" or "Vector3" or "Vector4" or "Vector2I" or "Vector3I" or "Quaternion" or "Color" } named && IsGodot(named);

        string HashHelper(string of)
        {
            const string four = "UnityHashOfFloat({0}) ^ UnityHashOfFloat({1}) << 2 ^ UnityHashOfFloat({2}) >> 2 ^ UnityHashOfFloat({3}) >> 1";
            var (type, said, sum) = of switch
            {
                "Float" => ("float", ".NET's hash of a float: its bits, with 0 and -0 one number and every NaN another", "value == 0 ? 0 : value != value ? 2139095040 : Math.AsInt(value)"),
                "Long" => ("long", ".NET's hash of a long: its two halves in one", "int(value) ^ int(value >> 32)"),
                "Char" => ("char", ".NET's hash of a char", "int(value) | int(value) << 16"),
                "Vector2" => ("float2", "Unity's hash of a Vector2", "UnityHashOfFloat(value.x) ^ UnityHashOfFloat(value.y) << 2"),
                "Vector3" => ("float3", "Unity's hash of a Vector3", "UnityHashOfFloat(value.x) ^ UnityHashOfFloat(value.y) << 2 ^ UnityHashOfFloat(value.z) >> 2"),
                "Vector4" => ("float4", "Unity's hash of a Vector4", string.Format(four, "value.x", "value.y", "value.z", "value.w")),
                "Quaternion" => ("quaternion", "Unity's hash of a Quaternion", string.Format(four, "value.value.x", "value.value.y", "value.value.z", "value.value.w")),
                "Color" => ("Color", "Unity's hash of a Color", string.Format(four, "value.r", "value.g", "value.b", "value.a")),
                "Vector2Int" => ("int2", "Unity's hash of a Vector2Int", "value.x * 73856093 ^ value.y * 83492791"),
                _ => ("int3", "Unity's hash of a Vector3Int", "value.x ^ value.y << 4 ^ value.y >> 28 ^ value.z >> 4 ^ value.z << 28"),
            };
            if (sum.Contains("UnityHashOfFloat("))
                HashHelper("Float");
            string name = "UnityHashOf" + of;
            return Use(name, "// " + said + ".\nint " + name + "(" + type + " value)\n{\n    return " + sum + ";\n}\n");
        }

        // What `HashCode.Combine(a, b)` is written as: a whole number as it is, and anything else by its own hash
        string HashesTogether(IEnumerable<ExpressionSyntax> given)
        {
            string all = null;
            int count = 0;
            foreach (var one in given)
            {
                bool bare = one is IdentifierNameSyntax || one is MemberAccessExpressionSyntax || one is LiteralExpressionSyntax || one is InvocationExpressionSyntax || one is ElementAccessExpressionSyntax || one is ParenthesizedExpressionSyntax;
                string next = bare ? one.ToString() : "(" + one + ")";
                if (model.GetTypeInfo(one).Type?.SpecialType != SpecialType.System_Int32)
                    next += ".GetHashCode()";
                all = all == null ? next : (count > 1 ? "(" + all + ")" : all) + " * 31 + " + next;
                count++;
            }
            return all;
        }
    }
}
