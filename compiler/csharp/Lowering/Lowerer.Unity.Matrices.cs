// Unity's Matrix4x4 in simulated code, which is Purr's float4x4: one made of a place, a turn and a scale, as a cell of a
// Tilemap is laid with (Unity.Tilemaps), two multiplied, its numbers, and what it makes of a point or a direction.

using System;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsMatrix(ITypeSymbol type) => type is INamedTypeSymbol { Name: "Matrix4x4" } n && IsUnity(n);

        // `Matrix4x4.identity`, `at.inverse`, `at.m03`. Null for any other type's
        string MatrixMember(ExpressionSyntax m, ISymbol symbol, Func<string> receiver)
        {
            if (!IsMatrix(symbol.ContainingType))
                return null;
            string name = symbol.Name;
            if (name == "identity")
                return "float4x4.identity";
            if (name == "inverse" || name == "transpose")
                return "Math." + char.ToUpperInvariant(name[0]) + name.Substring(1) + "(" + receiver() + ")";
            // Row, then column: `m03` is the first number of the last column
            if (name.Length == 3 && name[0] == 'm' && name[1] is >= '0' and <= '3' && name[2] is >= '0' and <= '3')
                return Primary(receiver()) + ".c" + name[2] + "." + "xyzw"[name[1] - '0'];
            return RefuseAt(m, "PCS0533", $"`Matrix4x4.{name}` has no simulated version. Its numbers are `m00` to `m33`, and `GetColumn(3)` is where it puts the origin.");
        }

        // `Matrix4x4.TRS(place, turn, scale)`, `at.MultiplyPoint3x4(point)`. Null for any other type's
        string MatrixCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsMatrix(method.ContainingType))
                return null;
            var args = method.Parameters.Select((_, i) => Expression(ArgumentFor(call, method, i))).ToArray();
            string self() => Expression(ReceiverOf(call));
            switch (method.Name)
            {
                case "TRS": case "Translate": case "Scale":
                    return "float4x4." + method.Name + "(" + string.Join(", ", args) + ")";
                case "Rotate":
                    return "float4x4.TRS(float3(0, 0, 0), " + args[0] + ", float3(1, 1, 1))";
                case "Transpose": case "Inverse":
                    return "Math." + method.Name + "(" + args[0] + ")";
                case "MultiplyPoint3x4":
                    return "Math.Transform(" + self() + ", " + args[0] + ")";
                case "MultiplyVector":
                    return "Math.Rotate(" + self() + ", " + args[0] + ")";
                case "GetColumn" when model.GetConstantValue(ArgumentFor(call, method, 0)) is { HasValue: true, Value: int column } && column is >= 0 and <= 3:
                    return Primary(self()) + ".c" + column;
                case "GetColumn":
                    return RefuseAt(call, "PCS0533", "`Matrix4x4.GetColumn` needs the column's number written out in simulated code: `GetColumn(3)`.");
                case "MultiplyPoint":
                    return RefuseAt(call, "PCS0533", "`Matrix4x4.MultiplyPoint` has no simulated version. Use `MultiplyPoint3x4`, which does the same for a matrix made of a place, a turn and a scale.");
            }
            return RefuseAt(call, "PCS0533", $"`Matrix4x4.{method.Name}` has no simulated version.");
        }

        // `a * b` of two of them, or of one and a Vector4: Purr's Math.Mul. Null for any other
        string MatrixProduct(BinaryExpressionSyntax b, IMethodSymbol times) =>
            IsMatrix(times.ContainingType) ? "Math.Mul(" + Expression(b.Left) + ", " + Expression(b.Right) + ")" : null;
    }
}
