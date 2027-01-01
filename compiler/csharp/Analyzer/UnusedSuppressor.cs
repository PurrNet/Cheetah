// A method marked [Simulate], [View], [On<T>], [OnChanged], [Command] or [ShouldPredict] is called by the simulation, never by the game's
// own C#: Visual Studio's and VS Code's IDE0051 ("private member is unused") would grey it out and offer to delete it. This
// suppresses that diagnostic on such a method, as Microsoft.Unity.Analyzers does for Unity's messages. (Rider reads
// JetBrains' MeansImplicitUse on the attributes themselves, in PurrNet.Cheetah.Api.) A [ViewCall] or a [Worker] is called by
// the game's own code, so one nothing calls is unused.

using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;

namespace PurrNet.Cheetah.CSharp
{
    [DiagnosticAnalyzer(LanguageNames.CSharp)]
    public sealed class UnusedSuppressor : DiagnosticSuppressor
    {
        // Outside the lowering's PCS0000 to PCS0999, which are PurrAnalyzer's diagnostics
        internal static readonly SuppressionDescriptor Rule = new SuppressionDescriptor("PCS1000", "IDE0051",
            "The simulation calls a method marked [Simulate], [View], [On<T>], [OnChanged], [Command] or [ShouldPredict]");

        public override ImmutableArray<SuppressionDescriptor> SupportedSuppressions => ImmutableArray.Create(Rule);

        public override void ReportSuppressions(SuppressionAnalysisContext context)
        {
            foreach (var diagnostic in context.ReportedDiagnostics)
            {
                var tree = diagnostic.Location.SourceTree;
                if (tree == null)
                    continue;
                var node = tree.GetRoot(context.CancellationToken).FindNode(diagnostic.Location.SourceSpan);
                var symbol = context.GetSemanticModel(tree).GetDeclaredSymbol(node, context.CancellationToken) as IMethodSymbol;
                if (symbol != null && Called(symbol))
                    context.ReportSuppression(Suppression.Create(Rule, diagnostic));
            }
        }

        static bool Called(IMethodSymbol method)
        {
            foreach (var attribute in method.GetAttributes())
            {
                var type = attribute.AttributeClass;
                if (type == null || type.ContainingNamespace?.ToDisplayString() != "PurrNet.Cheetah")
                    continue;
                switch (type.MetadataName)
                {
                    case "SimulateAttribute":
                    case "ViewAttribute":
                    case "OnAttribute`1":
                    case "OnChangedAttribute":
                    case "CommandAttribute":
                    case "ShouldPredictAttribute":
                        return true;
                }
            }
            return false;
        }
    }
}
