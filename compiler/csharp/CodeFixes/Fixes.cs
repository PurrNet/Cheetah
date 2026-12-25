// The quick fixes an IDE offers for the C# front end's diagnostics (FixOffers.cs has each fix and what it writes): each
// offer is a code action, and fix-all in a document, a project or a solution takes every offer of the same kind,
// which Roslyn's batch fixer merges into one change.

using System.Collections.Immutable;
using System.Composition;
using System.Linq;
using System.Threading.Tasks;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CodeActions;
using Microsoft.CodeAnalysis.CodeFixes;

namespace PurrNet.Cheetah.CSharp.CodeFixes
{
    [ExportCodeFixProvider(LanguageNames.CSharp, Name = "PurrNet Cheetah"), Shared]
    public sealed class PurrFixes : CodeFixProvider
    {
        public override ImmutableArray<string> FixableDiagnosticIds => FixOffers.Ids;

        public override FixAllProvider GetFixAllProvider() => WellKnownFixAllProviders.BatchFixer;

        public override async Task RegisterCodeFixesAsync(CodeFixContext context)
        {
            var root = await context.Document.GetSyntaxRootAsync(context.CancellationToken).ConfigureAwait(false);
            // The semantic model, asked for only where an offer reads it
            SemanticModel model = null;
            if (context.Diagnostics.Any(d => FixOffers.NeedsModel(d.Id)))
                model = await context.Document.GetSemanticModelAsync(context.CancellationToken).ConfigureAwait(false);
            foreach (var diagnostic in context.Diagnostics)
            {
                var explanation = diagnostic.Descriptor.Description?.ToString();
                var message = diagnostic.Severity == DiagnosticSeverity.Error && !string.IsNullOrEmpty(explanation)
                    ? explanation : diagnostic.GetMessage();
                foreach (var offer in FixOffers.For(diagnostic.Id, message, diagnostic.Location.SourceSpan, root, () => model))
                {
                    var made = offer;
                    context.RegisterCodeFix(CodeAction.Create(made.Title,
                        _ => Task.FromResult(context.Document.WithSyntaxRoot(made.Whole())), made.Key), diagnostic);
                }
            }
        }
    }
}
