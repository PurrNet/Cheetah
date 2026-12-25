// C# 12/13 [InterceptsLocation] generator for Godot C# [Command] and [Worker] calls.
// Unity rewrites plain-C# calls to [Command] methods in its IL post-processor (PurrPostProcessor);
// Godot .NET has no IL weaver, so this source generator intercepts plain-C# calls to [Command]
// methods on simulated classes and routes them directly to PurrNet.Cheetah.Commands.Submit(...).
// A [Worker]'s call is routed the same way to PurrNet.Cheetah.Workers.Start(...), which starts the game's
// compiled worker, also outside a match.
// Runs only when targeting Godot (Lowerer.DetectHost(compilation) == SimulationHost.Godot).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Generator
    {
        // Roslyn 4.11+ (.NET 8.0.4xx / .NET 9+) exposes CSharpExtensions.GetInterceptableLocation(SemanticModel, InvocationExpressionSyntax, CancellationToken)
        // which returns an InterceptableLocation { int Version, string Data }. Called via reflection so this
        // analyzer keeps targeting Microsoft.CodeAnalysis.CSharp 4.3.1 (Unity 6000.0 compatibility).
        static readonly MethodInfo getInterceptableLocation = typeof(Microsoft.CodeAnalysis.CSharp.CSharpExtensions)
            .GetMethods(BindingFlags.Public | BindingFlags.Static)
            .FirstOrDefault(m =>
            {
                if (m.Name != "GetInterceptableLocation") return false;
                var ps = m.GetParameters();
                return ps.Length == 3
                    && ps[0].ParameterType == typeof(SemanticModel)
                    && ps[1].ParameterType == typeof(InvocationExpressionSyntax)
                    && ps[2].ParameterType == typeof(CancellationToken);
            });

        static bool HasInterceptorNamespace(IReadOnlyDictionary<string, string> features, string key)
        {
            if (features == null || !features.TryGetValue(key, out var value) || string.IsNullOrEmpty(value))
                return false;
            foreach (var part in value.Split(';'))
            {
                if (string.Equals(part.Trim(), "PurrNet.Cheetah.Generated", StringComparison.Ordinal))
                    return true;
            }
            return false;
        }

        static string GodotCommandInterceptors(Compilation compilation, CancellationToken cancel)
        {
            if (Lowerer.DetectHost(compilation) != SimulationHost.Godot)
                return "";

            // Only emit [InterceptsLocation] when the host compilation opted into interceptors
            // (set by PurrNet.Cheetah.Godot.props during dotnet build; absent in purr-cs lowering runs).
            bool interceptorsEnabled = false;
            foreach (var tree in compilation.SyntaxTrees)
            {
                if (tree.Options is CSharpParseOptions csharpOpts
                    && (HasInterceptorNamespace(csharpOpts.Features, "InterceptorsNamespaces")
                        || HasInterceptorNamespace(csharpOpts.Features, "InterceptorsPreviewNamespaces")))
                {
                    interceptorsEnabled = true;
                    break;
                }
            }
            if (!interceptorsEnabled)
            {
                foreach (var tree in compilation.SyntaxTrees)
                {
                    // purr-cs runs this generator to read the lowering, with only GODOT defined.
                    // A .NET game build must also have the call interception enabled by the addon.
                    if (!tree.Options.PreprocessorSymbolNames.Contains("NET8_0_OR_GREATER") ||
                        !(tree.GetText(cancel).ToString().Contains("Native") || tree.GetText(cancel).ToString().Contains("Worker"))) continue;
                    foreach (var method in tree.All<MethodDeclarationSyntax>())
                    {
                        if (method.AttributeLists.Count == 0) continue;
                        var symbol = compilation.GetSemanticModel(tree).GetDeclaredSymbol(method, cancel);
                        if (Lowerer.IsNativeEntry(symbol) || Lowerer.IsWorker(symbol))
                            return "#error [Native] and [Worker] need direct call interception. Import addons/purr/csharp/PurrNet.Cheetah.Godot.props and rebuild with a recent .NET SDK.\n";
                    }
                }
                return "";
            }

            var calls = new List<(IMethodSymbol Method, int Version, string Data, string FilePath, int Line, int Col)>();
            var works = new List<(IMethodSymbol Method, int Version, string Data, string FilePath, int Line, int Col)>(); // [Worker] calls
            var unsent = new StringBuilder(); // Calls this compiler can't intercept: errors, each on its own line of the game's
            foreach (var tree in compilation.SyntaxTrees)
            {
                cancel.ThrowIfCancellationRequested();
                var root = tree.GetRoot(cancel);
                if (!root.Under<InvocationExpressionSyntax>().Any())
                    continue;
                SemanticModel model = null;
                foreach (var inv in root.Under<InvocationExpressionSyntax>())
                {
                    cancel.ThrowIfCancellationRequested();
                    if (IsInsideSimulatedCode(inv, tree, compilation, ref model))
                        continue;
                    model ??= compilation.GetSemanticModel(tree);
                    var symbol = model.GetSymbolInfo(inv, cancel).Symbol as IMethodSymbol;
                    bool worker = Lowerer.IsWorker(symbol);
                    bool native = Lowerer.IsNativeEntry(symbol);
                    if (symbol == null || !worker && !native && !IsCommand(symbol))
                        continue;
                    // Interceptors only handle ordinary non-generic accessible methods (or static methods on simulated classes).
                    if (symbol.MethodKind != MethodKind.Ordinary || symbol.IsGenericMethod)
                        continue;
                    if (native)
                    {
                        if (!symbol.IsStatic || symbol.ContainingType.IsGenericType || symbol.Parameters.Any(p => p.RefKind != RefKind.None)) continue;
                    }
                    else if (worker)
                    {
                        // What the lowering refuses of a worker (PCS0597) is left a plain call
                        if (!symbol.IsStatic || symbol.ContainingType.IsGenericType || WorkerResult(symbol) == null || HiddenWorker(symbol) != null
                            || symbol.Parameters.Any(p => p.RefKind != RefKind.None))
                            continue;
                    }
                    else
                    {
                        if (HiddenCommand(symbol) != null) // The lowering refuses the call (PGC0008)
                            continue;
                        if (!symbol.IsStatic && !IsGodotSimulatedNode(symbol.ContainingType))
                            continue;
                    }

                    int version = 0;
                    string data = null;
                    if (getInterceptableLocation != null)
                    {
                        try
                        {
                            var loc = getInterceptableLocation.Invoke(null, new object[] { model, inv, cancel });
                            if (loc != null)
                            {
                                var vt = loc.GetType();
                                version = (int)(vt.GetProperty("Version")?.GetValue(loc) ?? 0);
                                data = vt.GetProperty("Data")?.GetValue(loc) as string;
                            }
                        }
                        catch
                        {
                            version = 0;
                            data = null;
                        }
                    }

                    string filePath = null;
                    int line = 0, col = 0;
                    if (version == 0 || string.IsNullOrEmpty(data))
                    {
                        // A compiler before 4.11 intercepts no `arena?.Restart()`
                        if (inv.Expression is MemberBindingExpressionSyntax)
                        {
                            var at = tree.GetLineSpan(inv.Span);
                            unsent.Append("#line ").Append(at.StartLinePosition.Line + 1).Append(" \"").Append(at.Path).Append("\"\n#error ")
                                .Append("This .NET SDK can't send the command `").Append(symbol.Name).Append("` through `?.`. Install .NET SDK 8.0.400 or newer, or write `if (x != null) x.")
                                .Append(symbol.Name).Append("(...);`.\n");
                            continue;
                        }
                        var nameToken = CommandNameToken(inv);
                        if (nameToken.IsKind(SyntaxKind.None))
                            continue;
                        var span = tree.GetLineSpan(nameToken.Span);
                        filePath = span.Path;
                        line = span.StartLinePosition.Line + 1;
                        col = span.StartLinePosition.Character + 1;
                    }
                    (worker || native ? works : calls).Add((symbol, version, data, filePath, line, col));
                }
            }

            if (calls.Count == 0 && works.Count == 0)
                return unsent.ToString();

            bool useV1 = calls.Concat(works).Any(c => c.Version > 0 && !string.IsNullOrEmpty(c.Data));
            bool useLegacy = calls.Concat(works).Any(c => c.Version == 0 || string.IsNullOrEmpty(c.Data));

            var sb = new StringBuilder();
            sb.Append("// Generated by PurrNet.Cheetah. Routes plain Godot C# [Command] and [Worker] calls to /root/Purr. Don't edit.\n");
            sb.Append("#pragma warning disable\n");
            sb.Append("namespace System.Runtime.CompilerServices\n{\n");
            sb.Append("    [global::System.AttributeUsage(global::System.AttributeTargets.Method, AllowMultiple = true)]\n");
            sb.Append("    file sealed class InterceptsLocationAttribute : global::System.Attribute\n    {\n");
            if (useV1)
                sb.Append("        public InterceptsLocationAttribute(int version, string data) { }\n");
            if (useLegacy)
                sb.Append("        public InterceptsLocationAttribute(string filePath, int line, int character) { }\n");
            sb.Append("    }\n}\n\n");

            sb.Append("namespace PurrNet.Cheetah.Generated\n{\n");
            void Intercepts((IMethodSymbol Method, int Version, string Data, string FilePath, int Line, int Col) call)
            {
                if (call.Version > 0 && !string.IsNullOrEmpty(call.Data))
                {
                    sb.Append("        [global::System.Runtime.CompilerServices.InterceptsLocation(")
                      .Append(call.Version).Append(", ")
                      .Append(SymbolDisplay.FormatLiteral(call.Data, quote: true))
                      .Append(")]\n");
                }
                else
                {
                    sb.Append("        [global::System.Runtime.CompilerServices.InterceptsLocation(")
                      .Append(SymbolDisplay.FormatLiteral(call.FilePath ?? "", quote: true)).Append(", ")
                      .Append(call.Line).Append(", ").Append(call.Col).Append(")]\n");
                }
            }
            if (calls.Count > 0)
                sb.Append("    internal static class PurrGodotCommandInterceptors\n    {\n");

            // Group call sites by target method symbol so one interceptor method serves all call sites of that command.
            int idx = 0;
            foreach (var group in calls.GroupBy(c => c.Method, SymbolEqualityComparer.Default))
            {
                var method = (IMethodSymbol)group.Key;
                foreach (var call in group)
                    Intercepts(call);

                string purrName = Lowerer.QualifiedMethod(method);
                var paramDecls = new List<string>();
                if (!method.IsStatic)
                    paramDecls.Add("this " + method.ContainingType.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + " @this");
                foreach (var p in method.Parameters)
                {
                    string prefix = p.RefKind switch
                    {
                        RefKind.Ref => "ref ",
                        RefKind.Out => "out ",
                        RefKind.In => "in ",
                        _ => p.IsParams ? "params " : ""
                    };
                    paramDecls.Add(prefix + p.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + " " + Escape(p.Name) + Default(p));
                }

                var payload = method.Parameters.Where(p => IsCommandPayload(method, p)).ToList();
                string entityExpr = "null";
                if (!method.IsStatic)
                {
                    entityExpr = "@this != null ? (global::PurrNet.Cheetah.Entity?)((global::PurrNet.Cheetah.ISimulatedNode)@this).Entity : null";
                }
                else
                {
                    var firstEntity = method.Parameters.FirstOrDefault(p => p.Type is INamedTypeSymbol t && IsEntity(t));
                    if (firstEntity != null)
                        entityExpr = Escape(firstEntity.Name);
                }

                string valuesExpr = payload.Count == 0
                    ? "global::System.Array.Empty<object>()"
                    : "new object[] { " + string.Join(", ", payload.Select(p => Escape(p.Name))) + " }";

                sb.Append("        internal static void Intercept_").Append(idx++).Append('(')
                  .Append(string.Join(", ", paramDecls)).Append(")\n        {\n")
                  .Append("            global::PurrNet.Cheetah.Commands.Submit(")
                  .Append(SymbolDisplay.FormatLiteral(purrName, quote: true)).Append(", ")
                  .Append(entityExpr).Append(", ").Append(valuesExpr).Append(");\n")
                  .Append("        }\n");
            }
            if (calls.Count > 0)
                sb.Append("    }\n");

            // Worker calls always submit to a compiled queue.
            if (works.Count > 0)
                sb.Append("    internal static class PurrGodotWorkerInterceptors\n    {\n");
            idx = 0;
            foreach (var group in works.GroupBy(c => c.Method, SymbolEqualityComparer.Default))
            {
                var method = (IMethodSymbol)group.Key;
                if (Lowerer.IsNativeEntry(method))
                {
                    foreach (var call in group) Intercepts(call);
                    NativeInterceptor(sb, method, idx++);
                    continue;
                }
                string task = method.ReturnType.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
                string result = WorkerResult(method).ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
                string taken = string.Join(", ", method.Parameters.Select(p => p.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + " " + Escape(p.Name)));
                string passed = string.Join(", ", method.Parameters.Select(p => Escape(p.Name)));
                foreach (var call in group)
                    Intercepts(call);
                sb.Append("        internal static ").Append(task).Append(" Work_").Append(idx).Append('(').Append(taken).Append(")\n        {\n")
                  .Append("            return global::PurrNet.Cheetah.Workers.Start<").Append(result).Append(">(")
                  .Append(SymbolDisplay.FormatLiteral(Lowerer.QualifiedMethod(method), quote: true)).Append(", ")
                  .Append(SymbolDisplay.FormatLiteral(method.ContainingType.Name + "." + method.Name, quote: true)).Append(", ")
                  .Append(WorkerPriority(method)).Append(", ")
                  .Append(method.Parameters.Length == 0 ? "global::System.Array.Empty<object>()" : "new object[] { " + passed + " }")
                  .Append(");\n")
                  .Append("        }\n");
                idx++;
            }
            if (works.Count > 0)
                sb.Append("    }\n");

            sb.Append("}\n").Append(unsent);
            return sb.ToString();
        }

        static void NativeInterceptor(StringBuilder sb, IMethodSymbol method, int index)
        {
            const string arg = "global::PurrNet.Cheetah.NativeArgument";
            string name = Lowerer.QualifiedMethod(method);
            uint id = 2166136261;
            foreach (byte b in Encoding.UTF8.GetBytes(name)) id = unchecked((id ^ b) * 16777619);
            string TypeOf(ITypeSymbol t) => t.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
            string result = TypeOf(method.ReturnType);
            string taken = string.Join(", ", method.Parameters.Select(p => TypeOf(p.Type) + " v" + p.Ordinal));
            sb.AppendLine($"        internal static {result} Native_{index}({taken})");
            sb.AppendLine("        {");
            sb.AppendLine($"            global::System.Span<{arg}> args = stackalloc {arg}[{method.Parameters.Length + 1}];");
            if (method.ReturnsVoid) sb.AppendLine("            args[0] = default;");
            else
            {
                sb.AppendLine($"            {result} result = default;");
                sb.AppendLine($"            args[0] = {arg}.Scalar(ref result);");
            }
            foreach (var p in method.Parameters)
            {
                int i = p.Ordinal;
                if (p.Type is IArrayTypeSymbol array)
                {
                    sb.AppendLine($"            global::System.ArgumentNullException.ThrowIfNull(v{i});");
                    sb.AppendLine($"            using var pin{i} = global::System.MemoryExtensions.AsMemory(v{i}).Pin();");
                    sb.AppendLine($"            args[{i+1}] = {arg}.Buffer<{TypeOf(array.ElementType)}>(pin{i}, v{i}.Length);");
                }
                else sb.AppendLine($"            args[{i+1}] = {arg}.Scalar(ref v{i});");
            }
            sb.AppendLine($"            {arg}.Call({id}u, args, {SymbolDisplay.FormatLiteral(name, true)});");
            if (!method.ReturnsVoid) sb.AppendLine("            return result;");
            sb.AppendLine("        }");
        }

        // What a [Worker] returns in its PurrTask<T>, or null for one that returns anything else (PCS0597)
        static ITypeSymbol WorkerResult(IMethodSymbol worker) =>
            worker.ReturnType is INamedTypeSymbol task && task.Name == "PurrTask" && task.TypeArguments.Length == 1
            && Lowerer.NamespaceEquals(task.ContainingNamespace, "PurrNet.Cheetah") ? task.TypeArguments[0] : null;

        // The number of the priority its [Worker(...)] says: 0 normal, 1 urgent, 2 background
        static int WorkerPriority(IMethodSymbol worker)
        {
            var mark = worker.GetAttributes().FirstOrDefault(a => a.AttributeClass?.Name == "WorkerAttribute");
            return mark != null && mark.ConstructorArguments.Length == 1 && mark.ConstructorArguments[0].Value != null
                ? Convert.ToInt32(mark.ConstructorArguments[0].Value) : 0;
        }

        // What starts a worker's call is a class of its own, so it names the worker's class and what it takes and
        // gives: the type to make internal for that, or null where it can. The method itself may be private.
        internal static string HiddenWorker(IMethodSymbol worker)
        {
            if (!IsAccessibleType(worker.ContainingType))
                return worker.ContainingType.Name;
            var hidden = worker.Parameters.Select(p => p.Type).Append(WorkerResult(worker)).FirstOrDefault(t => t != null && !IsAccessibleType(t));
            return hidden?.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
        }

        static bool IsCommandPayload(IMethodSymbol method, IParameterSymbol p)
        {
            if (p.GetAttributes().Any(a => a.AttributeClass?.Name == "SenderAttribute"))
                return false;
            var type = p.Type as INamedTypeSymbol;
            if (type == null)
                return true;
            // Nodes also implement IComponent. The bridge sends their entity reference as a value.
            if (IsGodotSimulatedNode(type))
                return true;
            // Instance commands on Simulated* target `this.Entity`, so any Entity parameter is payload;
            // static commands use the first Entity parameter as target entity.
            if (IsEntity(type))
                return !method.IsStatic || !SymbolEqualityComparer.Default.Equals(method.Parameters.FirstOrDefault(first => first.Type is INamedTypeSymbol t && IsEntity(t)), p);
            if ((type.Name == "World" || type.Name == "Query") && Lowerer.NamespaceEquals(type.ContainingNamespace, "PurrNet.Cheetah"))
                return false;
            if (type.AllInterfaces.Any(i => (i.Name == "IComponent" || i.Name == "ISingleton" || i.Name == "IInput" || i.Name == "IScene") && Lowerer.NamespaceEquals(i.ContainingNamespace, "PurrNet.Cheetah")))
                return false;
            if (Lowerer.IsApiSpace(type.ContainingNamespace) && type.DeclaringSyntaxReferences.Length == 0 && type.IsValueType)
                return false;
            return true;
        }

        static bool IsGodotSimulatedNode(INamedTypeSymbol type) =>
            type != null && type.AllInterfaces.Any(i => i.Name == "ISimulatedNode" && Lowerer.NamespaceEquals(i.ContainingNamespace, "PurrNet.Cheetah"));

        // The interceptor is a class of its own, so it names the command, its class and what it takes: what to make
        // internal for that, or null where it can. A call left as it is would run the command's body on this machine alone.
        internal static string HiddenCommand(IMethodSymbol command)
        {
            if (command.DeclaredAccessibility != Accessibility.Public && command.DeclaredAccessibility != Accessibility.Internal
                && command.DeclaredAccessibility != Accessibility.ProtectedOrInternal)
                return command.Name;
            if (!IsAccessibleType(command.ContainingType))
                return command.ContainingType.Name;
            return command.Parameters.FirstOrDefault(p => !IsAccessibleType(p.Type))?.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
        }

        internal static bool IsAccessibleType(ITypeSymbol type)
        {
            if (type == null) return false;
            if (type is IArrayTypeSymbol arr) return IsAccessibleType(arr.ElementType);
            if (type is INamedTypeSymbol named)
            {
                if (named.DeclaredAccessibility != Accessibility.Public && named.DeclaredAccessibility != Accessibility.Internal && named.DeclaredAccessibility != Accessibility.NotApplicable)
                    return false;
                if (named.ContainingType != null && !IsAccessibleType(named.ContainingType))
                    return false;
                foreach (var arg in named.TypeArguments)
                    if (!IsAccessibleType(arg)) return false;
            }
            return true;
        }

        static SyntaxToken CommandNameToken(InvocationExpressionSyntax inv)
        {
            if (inv.Expression is MemberAccessExpressionSyntax ma)
                return ma.Name.Identifier;
            if (inv.Expression is SimpleNameSyntax sn)
                return sn.Identifier;
            return default;
        }

        // Do not intercept calls inside simulated code ([Simulate], [On<T>] without [Local], or [Command]),
        // EXCEPT when inside a `View(() => ...)` lambda (which runs as plain C# on this machine!).
        static bool IsInsideSimulatedCode(InvocationExpressionSyntax inv, SyntaxTree tree, Compilation compilation, ref SemanticModel model)
        {
            for (SyntaxNode cur = inv.Parent; cur != null; cur = cur.Parent)
            {
                if (cur is AnonymousFunctionExpressionSyntax && cur.Parent is ArgumentSyntax arg && arg.Parent is ArgumentListSyntax al && al.Parent is InvocationExpressionSyntax outer)
                {
                    if (outer.Expression is IdentifierNameSyntax id && id.Identifier.ValueText == "View"
                        || outer.Expression is MemberAccessExpressionSyntax ma && ma.Name.Identifier.ValueText == "View")
                        return false;
                }
                if (cur is MethodDeclarationSyntax md)
                {
                    if (md.AttributeLists.Count == 0)
                        return false;
                    model ??= compilation.GetSemanticModel(tree);
                    var m = model.GetDeclaredSymbol(md) as IMethodSymbol;
                    if (m == null) return false;
                    bool hasSim = m.GetAttributes().Any(a => a.AttributeClass?.Name == "SimulateAttribute" && Lowerer.NamespaceEquals(a.AttributeClass.ContainingNamespace, "PurrNet.Cheetah"));
                    bool hasCmd = IsCommand(m);
                    bool hasOn = m.GetAttributes().Any(a => a.AttributeClass?.Name == "OnAttribute" && Lowerer.NamespaceEquals(a.AttributeClass.ContainingNamespace, "PurrNet.Cheetah"));
                    bool hasLocal = m.GetAttributes().Any(a => a.AttributeClass?.Name == "LocalAttribute" && Lowerer.NamespaceEquals(a.AttributeClass.ContainingNamespace, "PurrNet.Cheetah"));
                    return hasSim || hasCmd || (hasOn && !hasLocal);
                }
            }
            return false;
        }
    }
}
