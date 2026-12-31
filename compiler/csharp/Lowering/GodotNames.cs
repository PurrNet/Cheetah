// What Godot's own source generators write beside each script, which a game's code names: `SignalName.Hit`, `MethodName.Fire`,
// `PropertyName.Hp`, the event of each [Signal] (`gun.Hit += OnHit`) and its `EmitSignalHit(...)`. The project's build has them
// from Godot (Godot.SourceGenerators). purr-cs reads the scripts by themselves, and Purr's generator is shown nothing another
// writes, so each is given the names, and no more.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public static class GodotNames
    {
        // The scripts with their names beside them, each class's in a file of its own, called as Godot calls it
        public static Compilation Beside(Compilation game, CancellationToken cancel = default)
        {
            if (!(game.SyntaxTrees.FirstOrDefault()?.Options is CSharpParseOptions parse))
                return game;
            var written = new List<SyntaxTree>();
            var seen = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            foreach (var tree in game.SyntaxTrees)
            {
                var model = game.GetSemanticModel(tree);
                foreach (var declared in tree.GetRoot(cancel).DescendantNodes(n => n is CompilationUnitSyntax || n is BaseNamespaceDeclarationSyntax || n is TypeDeclarationSyntax).OfType<ClassDeclarationSyntax>())
                    if (model.GetDeclaredSymbol(declared, cancel) is INamedTypeSymbol type && IsScript(type) && seen.Add(type))
                        written.Add(CSharpSyntaxTree.ParseText(Names(type), parse, "Godot.SourceGenerators/" + type.ToDisplayString().Replace('<', '(').Replace('>', ')') + "_ScriptNames.generated.cs"));
            }
            return written.Count == 0 ? game : game.AddSyntaxTrees(written);
        }

        static bool IsScript(INamedTypeSymbol type)
        {
            if (!Partial(type))
                return false;
            for (var at = type.BaseType; at != null; at = at.BaseType)
                if (at.Name == "GodotObject" && at.ContainingNamespace?.ToDisplayString() == "Godot")
                    return true;
            return false;
        }

        static bool Partial(INamedTypeSymbol type) =>
            type.DeclaringSyntaxReferences.Length > 0 && type.DeclaringSyntaxReferences.All(r => r.GetSyntax() is TypeDeclarationSyntax t && t.Modifiers.Any(SyntaxKind.PartialKeyword))
            && (type.ContainingType == null || Partial(type.ContainingType));

        static readonly SymbolDisplayFormat Whole = SymbolDisplayFormat.FullyQualifiedFormat;

        static string Names(INamedTypeSymbol type)
        {
            var signals = type.GetTypeMembers().Where(t => t.TypeKind == TypeKind.Delegate && t.Name.EndsWith("EventHandler", StringComparison.Ordinal) && t.Name.Length > "EventHandler".Length
                && t.GetAttributes().Any(a => a.AttributeClass?.Name == "SignalAttribute")).ToList();
            string Named(INamedTypeSymbol signal) => signal.Name.Substring(0, signal.Name.Length - "EventHandler".Length);
            var text = new StringBuilder("#pragma warning disable\n");
            int open = 0;
            if (type.ContainingNamespace is { IsGlobalNamespace: false } space)
            {
                text.Append("namespace ").Append(space.ToDisplayString()).Append(" {\n");
                open++;
            }
            var around = new List<INamedTypeSymbol>();
            for (var at = type; at != null; at = at.ContainingType)
                around.Insert(0, at);
            foreach (var at in around)
            {
                text.Append("partial ").Append(at.IsRecord ? "record " : at.TypeKind == TypeKind.Struct ? "struct " : "class ").Append(at.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)).Append(" {\n");
                open++;
            }
            Class(text, type, "SignalName", signals.Select(Named));
            Class(text, type, "MethodName", type.GetMembers().OfType<IMethodSymbol>().Where(m => m.MethodKind == MethodKind.Ordinary && !m.IsImplicitlyDeclared).Select(m => m.Name));
            Class(text, type, "PropertyName", type.GetMembers().Where(m => !m.IsStatic && !m.IsImplicitlyDeclared && (m is IFieldSymbol || m is IPropertySymbol { IsIndexer: false })).Select(m => m.Name));
            foreach (var signal in signals)
            {
                string name = Named(signal), of = signal.ToDisplayString(Whole);
                // (one the script has a member of its own by is said by its build)
                if (type.GetMembers(name).Length == 0)
                    text.Append("public event ").Append(of).Append(" @").Append(name).Append(" { add { } remove { } }\n");
                if (type.GetMembers("EmitSignal" + name).Length == 0)
                    text.Append("protected void EmitSignal").Append(name).Append('(').Append(string.Join(", ", signal.DelegateInvokeMethod.Parameters.Select(p => p.Type.ToDisplayString(Whole) + " @" + p.Name))).Append(") { }\n");
            }
            return text.Append('}', open).Append('\n').ToString();
        }

        // A class of names, under that of the nearest class above that has one: every script here, and Godot's own
        static void Class(StringBuilder text, INamedTypeSymbol type, string name, IEnumerable<string> names)
        {
            if (type.GetMembers(name).Length > 0)
                return;
            string above = null;
            for (var at = type.BaseType; at != null && above == null; at = at.BaseType)
                if (at.GetTypeMembers(name).Any(t => !t.IsStatic) || at.DeclaringSyntaxReferences.Length > 0 && IsScript(at))
                    above = at.ToDisplayString(Whole) + "." + name;
            text.Append("public new class ").Append(name).Append(above == null ? "" : " : " + above).Append(" {\n");
            foreach (string one in names.Distinct())
                if (SyntaxFacts.IsValidIdentifier(one) && one != name)
                    text.Append("public new static readonly global::Godot.StringName @").Append(one).Append(" = \"").Append(one).Append("\";\n");
            text.Append("}\n");
        }
    }
}
