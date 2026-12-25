// Whether an assembly holds game code: C# the lowering writes as Purr. The analyzer asks before it lowers, and the
// generator before it marks the assembly with the lowering that read it.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public static class GameCode
    {
        // dev.purrnet.cheetah's assemblies and dev.purrnet.cheetah.generated's, which hold no game code (PurrCSharp.PackageAssemblies in the
        // package says the same)
        public static readonly string[] PackageAssemblies =
        {
            "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Godot.Api", "PurrNet.Cheetah.Game", "PurrNet.Cheetah.Runtime", "PurrNet.Cheetah.Runtime.CSharp", "PurrNet.Cheetah.Runtime.URP", "PurrNet.Cheetah.Editor", "PurrNet.Cheetah.Editor.Android",
            "PurrNet.Cheetah.Editor.iOS", "Unity.PurrNet.Cheetah.CodeGen",
        };

        // An assembly that could hold game code: one compiled against Purr's API that is neither the API itself
        // (PurrNet.Cheetah.Api, whose asmdef's folder holds the analyzer, so Unity runs it there too) nor one of the package's,
        // by name: dev.purrnet.cheetah.generated's data structs (PurrNet.Cheetah.Game) are the Purr types they're written from, and
        // PurrNet.Cheetah.Runtime.CSharp is the runtime's. A game's own assembly may be named PurrNet.Cheetah.Anything else.
        public static bool MayHold(Compilation compilation)
        {
            var marker = compilation.GetTypeByMetadataName("PurrNet.Cheetah.IComponent");
            if (marker == null || SymbolEqualityComparer.Default.Equals(marker.ContainingAssembly, compilation.Assembly))
                return false;
            return compilation.AssemblyName == null || Array.IndexOf(PackageAssemblies, compilation.AssemblyName) < 0;
        }

        // Whether the assembly has code Purr lowers: a type of its own implementing one of Purr's marker interfaces (a
        // class that derives from SimulatedIdentity is a component, so one with no method the simulation runs counts
        // too), or a method with one of Purr's attributes. Without Purr's API referenced, none. Read from the
        // assembly's declared symbols, which binds no method body.
        public static bool Has(Compilation compilation, CancellationToken cancel)
        {
            var markers = new[] { "IComponent", "ISingleton", "IEvent", "IInput", "IScene" }
                .Select(n => compilation.GetTypeByMetadataName("PurrNet.Cheetah." + n)).Where(t => t != null).ToList();
            if (markers.Count == 0)
                return false;
            // ...or an attribute of Purr's on the assembly: `[assembly: Settings(...)]` alone is the game's settings,
            // which a Unity project whose game is its scenes (Unity's own Rigidbody2D and colliders, and no script
            // of the game's) has as its only C#
            if (compilation.Assembly.GetAttributes().Any(a => IsPurrs(a.AttributeClass)))
                return true;
            var pending = new Stack<INamespaceOrTypeSymbol>();
            pending.Push(compilation.Assembly.GlobalNamespace);
            while (pending.Count > 0)
            {
                cancel.ThrowIfCancellationRequested();
                var at = pending.Pop();
                foreach (var member in at.GetMembers())
                {
                    if (member is INamespaceSymbol ns)
                    {
                        pending.Push(ns);
                        continue;
                    }
                    if (!(member is INamedTypeSymbol type) || type.DeclaringSyntaxReferences.Length == 0)
                        continue;
                    if (type.AllInterfaces.Any(i => markers.Any(m => SymbolEqualityComparer.Default.Equals(i, m))))
                        return true;
                    foreach (var method in type.GetMembers().OfType<IMethodSymbol>())
                    {
                        if (Simulates(method))
                            return true;
                    }
                    pending.Push(type);
                }
            }
            return HasSubscriptionTree(compilation, cancel);
        }

        // An attribute of Purr's on it, but for [Dev], which a plain script's method has as well (Lowerer.Dev.cs)
        static bool Simulates(IMethodSymbol method) => method.GetAttributes().Any(a => IsPurrs(a.AttributeClass) && a.AttributeClass.Name != "DevAttribute");

        // Fast syntax-only check for plain-C# assemblies that call PurrEvents.Subscribe<T> or
        // SimulatedIdentity.Subscribe<T> without declaring any simulated types of their own.
        static bool HasSubscriptionTree(Compilation compilation, CancellationToken cancel)
        {
            foreach (var tree in compilation.SyntaxTrees)
            {
                cancel.ThrowIfCancellationRequested();
                if (MentionsPurrSubscribe(tree))
                    return true;
            }
            return false;
        }

        static bool MentionsPurrSubscribe(SyntaxTree tree)
        {
            var text = tree.GetText().ToString();
            if (text.IndexOf("Subscribe", StringComparison.Ordinal) < 0)
                return false;
            return text.IndexOf("PurrEvents", StringComparison.Ordinal) >= 0
                || text.IndexOf("PurrNet.Cheetah", StringComparison.Ordinal) >= 0;
        }

        // Every syntax tree that declares simulated code (a type implementing one of Purr's marker interfaces, a method
        // with one of Purr's attributes, or an assembly attribute of Purr's), and any source base types of those types.
        // Null when the assembly has no game code at all. Reads only declared symbols (binds no method bodies).
        public static HashSet<SyntaxTree> SimulatedTrees(Compilation compilation, CancellationToken cancel)
        {
            var markers = new[] { "IComponent", "ISingleton", "IEvent", "IInput", "IScene" }
                .Select(n => compilation.GetTypeByMetadataName("PurrNet.Cheetah." + n)).Where(t => t != null).ToList();
            if (markers.Count == 0)
                return null;
            HashSet<SyntaxTree> trees = null;
            void Add(SyntaxTree tree)
            {
                if (tree == null) return;
                (trees ??= new HashSet<SyntaxTree>()).Add(tree);
            }
            bool any = false;
            foreach (var attr in compilation.Assembly.GetAttributes())
            {
                if (!IsPurrs(attr.AttributeClass)) continue;
                any = true;
                Add(attr.ApplicationSyntaxReference?.SyntaxTree);
            }
            var types = new List<INamedTypeSymbol>();
            var pending = new Stack<INamespaceOrTypeSymbol>();
            pending.Push(compilation.Assembly.GlobalNamespace);
            while (pending.Count > 0)
            {
                cancel.ThrowIfCancellationRequested();
                var at = pending.Pop();
                foreach (var member in at is INamespaceSymbol space ? space.GetMembers() : at.GetTypeMembers().CastArray<INamespaceOrTypeSymbol>())
                {
                    if (member is INamedTypeSymbol type)
                    {
                        if (type.DeclaringSyntaxReferences.Length == 0) continue;
                        types.Add(type);
                    }
                    pending.Push(member);
                }
            }
            // The compiler declares a type's members and reads their marks when they are asked for, nearly all this
            // costs: on all the machine's threads
            var simulates = new bool[types.Count];
            Parallel.For(0, types.Count, new ParallelOptions { CancellationToken = cancel }, i =>
                simulates[i] = types[i].AllInterfaces.Any(at => markers.Any(m => SymbolEqualityComparer.Default.Equals(at, m))) || types[i].GetMembers().OfType<IMethodSymbol>().Any(Simulates));
            for (int i = 0; i < types.Count; i++)
            {
                if (!simulates[i]) continue;
                any = true;
                for (var current = types[i]; current != null && SymbolEqualityComparer.Default.Equals(current.ContainingAssembly, compilation.Assembly); current = current.BaseType)
                    foreach (var r in current.DeclaringSyntaxReferences)
                        Add(r.SyntaxTree);
            }
            foreach (var tree in compilation.SyntaxTrees)
            {
                cancel.ThrowIfCancellationRequested();
                if (MentionsPurrSubscribe(tree))
                {
                    any = true;
                    Add(tree);
                }
            }
            return any ? (trees ?? new HashSet<SyntaxTree>()) : null;
        }

        // Checks whether a cloned compilation has any C# parse/declaration error across the assembly, or any semantic
        // error in the syntax trees that hold simulated code. Runs on a Clone(), never on the compiler's own compilation.
        public static bool HasSimulatedErrors(Compilation cloned, HashSet<SyntaxTree> simulated, out HashSet<string> checkedPaths, CancellationToken cancel) =>
            HasSimulatedErrors(cloned, simulated, out checkedPaths, out _, cancel);

        public static bool HasSimulatedErrors(Compilation cloned, HashSet<SyntaxTree> simulated, out HashSet<string> checkedPaths,
            out Dictionary<SyntaxTree, SemanticModel> models, CancellationToken cancel)
        {
            checkedPaths = null;
            models = null;
            if (cloned.GetParseDiagnostics(cancel).Any(d => d.Severity == DiagnosticSeverity.Error)) return true;
            if (cloned.GetDeclarationDiagnostics(cancel).Any(d => d.Severity == DiagnosticSeverity.Error)) return true;
            var paths = new HashSet<string>(StringComparer.Ordinal);
            var built = new Dictionary<SyntaxTree, SemanticModel>(simulated.Count);
            if (simulated.Count <= 2)
            {
                foreach (var tree in simulated)
                {
                    var semantic = cloned.GetSemanticModel(tree);
                    if (semantic.GetDiagnostics(cancellationToken: cancel).Any(d => d.Severity == DiagnosticSeverity.Error))
                        return true;
                    built[tree] = semantic;
                    paths.Add(tree.FilePath ?? "");
                }
            }
            else
            {
                var list = simulated.ToArray();
                var resultModels = new SemanticModel[list.Length];
                int hasError = 0;
                System.Threading.Tasks.Parallel.For(0, list.Length, (i, state) =>
                {
                    if (Volatile.Read(ref hasError) != 0) { state.Stop(); return; }
                    var semantic = cloned.GetSemanticModel(list[i]);
                    if (semantic.GetDiagnostics(cancellationToken: cancel).Any(d => d.Severity == DiagnosticSeverity.Error))
                    {
                        Interlocked.Exchange(ref hasError, 1);
                        state.Stop();
                        return;
                    }
                    resultModels[i] = semantic;
                });
                if (hasError != 0) return true;
                for (int i = 0; i < list.Length; i++)
                {
                    built[list[i]] = resultModels[i];
                    paths.Add(list[i].FilePath ?? "");
                }
            }
            checkedPaths = paths;
            models = built;
            return false;
        }

        static bool IsPurrs(INamedTypeSymbol attribute) =>
            attribute != null && Lowerer.IsApiSpace(attribute.ContainingNamespace) && attribute.DeclaringSyntaxReferences.Length == 0;
    }
}
