using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        internal static bool IsNativeEntry(IMethodSymbol method) =>
            method != null && Has(method, "Native") && IsPurr(Attribute(method, "Native").AttributeClass, "NativeAttribute")
            && !MethodMarks.Any(k => Has(method, k));

        static bool IsUnityBuffer(ITypeSymbol t) => t is INamedTypeSymbol n && n.Name == "NativeArray" &&
            n.Arity == 1 && NamespaceEquals(n.ContainingNamespace, "Unity.Collections");

        static ITypeSymbol NativeElement(ITypeSymbol t) => t is IArrayTypeSymbol a && a.Rank == 1 ? a.ElementType :
            IsUnityBuffer(t) ? ((INamedTypeSymbol)t).TypeArguments[0] : null;

        static bool NativeValue(ITypeSymbol t) => t.IsUnmanagedType && !t.IsRefLikeType && !IsUnityBuffer(t) &&
            t.TypeKind != TypeKind.Pointer && t.TypeKind != TypeKind.FunctionPointer && !IsMarked(t) &&
            t.SpecialType != SpecialType.System_Char && t.SpecialType != SpecialType.System_IntPtr && t.SpecialType != SpecialType.System_UIntPtr;

        // A method group would invoke the original C# body. Roslyn intercepts direct calls only.
        void CheckGodotNativeCalls()
        {
            if (!IsGodotHost) return;
            var names = new System.Collections.Generic.HashSet<string>(lowered.OfType<IMethodSymbol>()
                .Where(m => IsNativeEntry(m) || IsWorker(m)).Select(m => m.Name));
            if (names.Count == 0) return;
            foreach (var tree in GameTrees(names))
            {
                var m = ModelOf(tree);
                foreach (var id in tree.All<IdentifierNameSyntax>())
                {
                    if (!names.Contains(id.Identifier.ValueText)) continue;
                    ExpressionSyntax member = id.Parent is MemberAccessExpressionSyntax access && access.Name == id ? access : id;
                    if (member.Parent is InvocationExpressionSyntax call && call.Expression == member) continue;
                    if (member.Parent is ArgumentSyntax arg && arg.Parent?.Parent is InvocationExpressionSyntax expr
                        && expr.Expression is IdentifierNameSyntax op && op.Identifier.ValueText == "nameof") continue;
                    var info = m.GetSymbolInfo(member);
                    if (IsWorker(info.Symbol as IMethodSymbol) || info.CandidateSymbols.OfType<IMethodSymbol>().Any(IsWorker))
                        Report(id, "PCS0597", "Godot C# intercepts direct [Worker] calls. Use a lambda that calls the worker directly instead of passing the method as a delegate.");
                    if (IsNativeEntry(info.Symbol as IMethodSymbol) || info.CandidateSymbols.OfType<IMethodSymbol>().Any(IsNativeEntry))
                        Report(id, "PCS0499", "Godot C# intercepts direct [Native] calls. Use a lambda that calls the method directly instead of passing the method as a delegate.");
                }
            }
        }

        void NativeEntry(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            if (!method.IsStatic || method.IsGenericMethod || method.ContainingType.IsGenericType || method.IsAsync ||
                method.IsExtern || method.IsAbstract || IsWorker(method) || Has(method, "ViewCall") || Has(method, "Local") ||
                method.ReturnsByRef || method.ReturnsByRefReadonly || syntax.Body == null && syntax.ExpressionBody == null)
            {
                Report(syntax.Identifier, "PCS0009", $"Write '{method.Name}' as a synchronous, non-generic [Native] static method with a body, or use [View, Native] for a view.");
                return;
            }
            if (!method.ReturnsVoid && !NativeValue(method.ReturnType))
            {
                Report(syntax.ReturnType, "PCS0499", "[Native] returns void or a plain value. Pass an output buffer as an argument to return many values.");
                return;
            }
            foreach (var p in method.Parameters)
            {
                if (p.RefKind != RefKind.None || p.IsParams || !NativeValue(NativeElement(p.Type) ?? p.Type))
                {
                    Report(syntax.ParameterList.Parameters[p.Ordinal], "PCS0499", $"[Native] needs a plain value or a one-dimensional buffer of plain values for '{p.Name}'. Pass it by value.");
                    return;
                }
            }
            if (IsGodotHost && (Generator.HiddenWorker(method) != null || !Generator.IsAccessibleType(method.ReturnType)))
            {
                Report(syntax.Identifier, "PCS0499", "Make the [Native] class, its parameters and its result types internal or public for the generated Godot call.");
                return;
            }
            Reach(method);
        }
    }
}
