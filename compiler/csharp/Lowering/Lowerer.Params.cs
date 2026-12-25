// `params int[] values`: the parameter is the list an array is, and a call that writes the values one by one hands it
// that list written out, as C#'s compiler makes the array.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A method's `params`, of an array: what a call may write one by one. What another program calls, and what no
        // name calls (a constructor, an operator, an indexer), says to take the array.
        string ParamsRefused(IParameterSymbol p)
        {
            if (!(p.Type is IArrayTypeSymbol array))
                return $"`params {p.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}` isn't supported in simulated code. Use an array: `params T[] {p.Name}`.";
            if (p.ContainingSymbol is IMethodSymbol { MethodKind: MethodKind.Ordinary or MethodKind.LocalFunction } method && !IsWorker(method) && !IsNativeEntry(method))
                return null;
            string of = array.ElementType.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
            return $"`params` works on a method, not here. Take the array, `{of}[] {p.Name}`, and pass one: `new {of}[] {{ ... }}`.";
        }

        // Whether an argument is one of the values a `params` takes, and not the array itself.
        static bool IsSpread(ArgumentSyntax argument, IMethodSymbol method, CachedModel m) =>
            ParameterOf(argument, method) is IParameterSymbol { IsParams: true } p && !Same(m.GetTypeInfo(argument.Expression).ConvertedType, p.Type);

        // The method's `params` where a call hands it values one by one, or none at all: null where it hands the array.
        static IParameterSymbol SpreadParameter(InvocationExpressionSyntax call, IMethodSymbol method, CachedModel m)
        {
            var last = method.Parameters.LastOrDefault();
            if (last?.IsParams != true)
                return null;
            var given = call.ArgumentList.Arguments.FirstOrDefault(a => Same(ParameterOf(a, method), last));
            return given == null || IsSpread(given, method, m) ? last : null;
        }

        // The list those values are, named where a parameter before it is left to its default.
        string SpreadArgument(InvocationExpressionSyntax call, IMethodSymbol method, IParameterSymbol parameter)
        {
            var arguments = call.ArgumentList.Arguments;
            var values = arguments.Where(a => Same(ParameterOf(a, method), parameter)).ToList();
            bool named = arguments.Count - values.Count < parameter.Ordinal || arguments.Any(a => a.NameColon != null);
            return (named ? parameter.Name + ": " : "") + "[" + string.Join(", ", values.Select(a => Expression(a.Expression))) + "]";
        }

        // Values written one by one are a new array's: each is stored in it, and a method that changes the array changes
        // one nobody else has, which the simulation hands only from a local.
        void SpreadArguments(SyntaxNode body)
        {
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || (method.ReducedFrom ?? method).DeclaringSyntaxReferences.Length == 0
                    || !(SpreadParameter(call, method, model) is IParameterSymbol parameter))
                    continue;
                var declared = (method.ReducedFrom ?? method).OriginalDefinition.Parameters.First(p => p.Name == parameter.Name);
                var values = call.ArgumentList.Arguments.Where(a => Same(ParameterOf(a, method), parameter)).ToList();
                if (CollectionParameterChanged(declared))
                {
                    string of = ((IArrayTypeSymbol)parameter.Type).ElementType.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
                    RefuseAt(call, "PCS0015", $"`{Short(call.Expression)}` changes `{parameter.Name}`, so store the array in a local first: `var made = new {of}[] {{ {string.Join(", ", values.Select(v => Short(v.Expression)))} }};`");
                }
            }
        }
    }
}
