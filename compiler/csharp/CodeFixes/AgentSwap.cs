// Unity's NavMeshAgent made the match's PurrNavMeshAgent in a simulated class: every place the class names the type, its
// path's statuses, what it says of the link it's on, and its path's corners, which the match's agent has as its own. An IDE offers it at any line the
// lowering refuses for one (FixOffers.cs), and the porter makes it over all it ports together (Porter.Agents.cs).

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp.CodeFixes
{
    public static class AgentSwap
    {
        // Whether a refusal is of an agent of Unity's (Lowerer.NavigationWords), which this mends
        public static bool Mends(string message) => message.Contains("then write `PurrNavMeshAgent` here") || MendsLink(message);

        // ...or of Unity's OffMeshLinkData, in a class that may have no agent of its own
        public static bool MendsLink(string message) => message.Contains("gives you a `Navigation.OffMeshLinkData`");

        static bool IsUnitys(ISymbol symbol, string name) =>
            symbol is INamedTypeSymbol type && type.Name == name && type.ContainingNamespace?.ToDisplayString() == "UnityEngine.AI";

        public static bool IsAgent(ISymbol symbol) => IsUnitys(symbol, "NavMeshAgent");

        // The nodes of `type` this changes, each with what it's changed to, given itself with what's in it changed
        public static Dictionary<SyntaxNode, Func<SyntaxNode, SyntaxNode>> Of(SyntaxNode type, SemanticModel model)
        {
            var swaps = new Dictionary<SyntaxNode, Func<SyntaxNode, SyntaxNode>>();
            // The API's name as the file can write it: in full where another using has one too, or this one's isn't there
            string Named(string name)
            {
                var at = model.LookupNamespacesAndTypes(type.SpanStart, null, name);
                return at.Length == 1 && at[0].ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah" ? name : "PurrNet.Cheetah." + name;
            }
            foreach (var node in type.DescendantNodes().OfType<ExpressionSyntax>())
            {
                // (the whole of a name with dots, not its last word)
                if (node.Parent is QualifiedNameSyntax qualified && qualified.Right == node || node.Parent is AliasQualifiedNameSyntax
                    || node.Parent is MemberAccessExpressionSyntax of && of.Name == node)
                    continue;
                // `agent.path.corners` and `agent.path.status`
                if (node is MemberAccessExpressionSyntax part && part.Expression is MemberAccessExpressionSyntax path && path.Name.Identifier.ValueText == "path"
                    && part.Name.Identifier.ValueText is "corners" or "status" && IsUnitys(model.GetTypeInfo(((MemberAccessExpressionSyntax)((MemberAccessExpressionSyntax)node).Expression).Expression).Type, "NavMeshAgent"))
                {
                    string its = part.Name.Identifier.ValueText == "corners" ? "corners" : "pathStatus";
                    swaps[node] = now =>
                    {
                        var whole = (MemberAccessExpressionSyntax)now;
                        return whole.WithExpression(((MemberAccessExpressionSyntax)whole.Expression).Expression).WithName((SimpleNameSyntax)SyntaxFactory.ParseName(its).WithTriviaFrom(whole.Name));
                    };
                    continue;
                }
                if (node is IdentifierNameSyntax { Identifier.ValueText: "var" } || !(node is NameSyntax || node is MemberAccessExpressionSyntax))
                    continue;
                var symbol = model.GetSymbolInfo(node).Symbol;
                string written = IsUnitys(symbol, "NavMeshAgent") ? Named("PurrNavMeshAgent")
                    : IsUnitys(symbol, "NavMeshPathStatus") && !(node.Parent is MemberAccessExpressionSyntax) ? Named("Navigation") + ".PathStatus"
                    : symbol is IFieldSymbol { IsConst: true } status && IsUnitys(status.ContainingType, "NavMeshPathStatus") ? Named("Navigation") + ".PathStatus." + status.Name.Substring("Path".Length)
                    : IsUnitys(symbol, "OffMeshLinkData") ? Named("Navigation") + ".OffMeshLinkData"
                    : null;
                if (written != null)
                    swaps[node] = now => (node is TypeSyntax && !(node.Parent is MemberAccessExpressionSyntax) && symbol is INamedTypeSymbol
                        ? SyntaxFactory.ParseTypeName(written) : SyntaxFactory.ParseExpression(written)).WithTriviaFrom(now);
            }
            return swaps;
        }

        public static SyntaxNode Swapped(SyntaxNode root, Dictionary<SyntaxNode, Func<SyntaxNode, SyntaxNode>> swaps) =>
            root.ReplaceNodes(swaps.Keys, (was, now) => swaps[was](now));

        // The fields of `type` the Inspector fills with an agent, which hold none once they're the match's: Unity keeps a
        // reference by its component, and the match's agent is another
        public static List<string> Dragged(TypeDeclarationSyntax type, SemanticModel model)
        {
            var fields = new List<string>();
            foreach (var field in type.Members.OfType<FieldDeclarationSyntax>())
            {
                foreach (var one in field.Declaration.Variables)
                {
                    if (!(model.GetDeclaredSymbol(one) is IFieldSymbol symbol) || symbol.IsStatic || symbol.IsConst || symbol.IsReadOnly)
                        continue;
                    bool Has(string name) => symbol.GetAttributes().Any(a => a.AttributeClass?.Name == name);
                    if (symbol.DeclaredAccessibility == Accessibility.Public ? Has("NonSerializedAttribute") : !Has("SerializeField"))
                        continue;
                    var of = symbol.Type is IArrayTypeSymbol array ? array.ElementType
                        : symbol.Type is INamedTypeSymbol { Name: "List", TypeArguments.Length: 1 } list ? list.TypeArguments[0] : symbol.Type;
                    if (IsUnitys(of, "NavMeshAgent"))
                        fields.Add(symbol.Name);
                }
            }
            return fields;
        }
    }
}
