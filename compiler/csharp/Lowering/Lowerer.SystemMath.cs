// `System.Math` and `System.MathF`: Purr's Math, of the number type C# picks (`Math.Sqrt` of a float is a double's).
// Sqrt, Floor and the like are exact on every machine; Sin, Pow and the like are Purr's own, the same bits everywhere,
// which is not .NET's last bit.

using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsSystemMath(INamedTypeSymbol type) =>
            type != null && (type.Name == "Math" || type.Name == "MathF") && NamespaceEquals(type.ContainingNamespace, "System");

        // A call of one of theirs. Null for any other call.
        string SystemMathCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsSystemMath(method.ContainingType))
                return null;
            string name = method.Name, said = method.ContainingType.Name + "." + name;
            var args = call.ArgumentList.Arguments;
            if (args.Any(a => a.NameColon != null))
                return Refused(call, $"`{said}` can't take named arguments in simulated code. Pass them in order.");
            // Each as the parameter's own type: an int handed to `Math.Sqrt(double)` is a double in C#
            var values = args.Select((a, i) =>
            {
                string value = Expression(a.Expression);
                var to = method.Parameters[i].Type;
                return Same(model.GetTypeInfo(a.Expression).Type, to) ? value : TypeName(to, a) + "(" + value + ")";
            }).ToList();
            string all = string.Join(", ", values);
            switch (name)
            {
                case "Abs": case "Sqrt": case "Floor": case "Pow": case "Exp": case "Log10": case "Log2":
                case "Sin": case "Cos": case "Tan": case "Asin": case "Acos": case "Atan": case "Atan2":
                case "Min": case "Max": case "Clamp":
                case "Log" when values.Count == 1:
                case "Round" when values.Count == 1: // (Halves to the even number, both)
                    return "Math." + name + "(" + all + ")";
                case "Ceiling": return "Math.Ceil(" + all + ")";
                case "Truncate": return "Math.Trunc(" + all + ")";
                // An int, of any number
                case "Sign": return "int(Math.Sign(" + all + "))";
                case "Log": return "(Math.Log(" + values[0] + ") / Math.Log(" + values[1] + "))";
                case "Round": return Refused(call, $"`{said}` takes one number in simulated code. For decimals, scale it: `{said}(x * 100) / 100`.");
            }
            return Refused(call, $"`{said}` has no simulated version. Use Abs, Min, Max, Clamp, Sign, Sqrt, Pow, Floor, Ceiling, Round, Truncate, Exp, Log, Sin, Cos, Tan or their inverses.");
        }
    }
}
