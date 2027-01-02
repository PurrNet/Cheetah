// What the passes that read C# as longer C# share (Lowerer.ReadAs.cs). There are twenty-four, each asked of the whole
// assembly, and most change nothing: what was bound and studied for one is the next one's too, until a pass writes a
// new compilation. Without it each pass binds and studies the assembly from the start, which in a game with a thousand
// plain files was most of its compile.

using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The compilation the passes have come to, and what is known of it.
        internal sealed partial class Reading
        {
            public readonly CancellationToken Cancel;
            readonly string root;
            readonly bool inProject;
            readonly Dictionary<SyntaxTree, List<MethodDeclarationSyntax>> simulated = new Dictionary<SyntaxTree, List<MethodDeclarationSyntax>>();
            Lowerer basis;
            readonly bool ahead;
            object nodes; // Keeps the files' lists of nodes (SyntaxNodes)

            // `simulated` is the files that declare simulated code, where they are known. With `ahead`, the whole assembly
            // is to be lowered, and what that asks of every line is read on all the machine's threads first
            public Reading(Compilation compilation, string root, bool inProject, CancellationToken cancel = default, Dictionary<SyntaxTree, SemanticModel> models = null,
                HashSet<SyntaxTree> simulated = null, bool ahead = false)
            {
                simulatedFiles = simulated;
                this.ahead = ahead;
                this.root = root;
                this.inProject = inProject;
                Cancel = cancel;
                Compilation = compilation;
                nodes = SyntaxNodes.Read(compilation.SyntaxTrees, cancel);
                if (models != null)
                    foreach (var kv in models)
                        Models[kv.Key] = new CachedModel(kv.Value);
            }

            public Compilation Compilation { get; private set; }
            public Dictionary<SyntaxTree, CachedModel> Models { get; private set; } = new Dictionary<SyntaxTree, CachedModel>();

            // A pass wrote a new compilation: what was known is of the one before it.
            public void Goes(Compilation on)
            {
                Compilation = on;
                nodes = SyntaxNodes.Read(on.SyntaxTrees, Cancel);
                Models = new Dictionary<SyntaxTree, CachedModel>();
                basis = null;
                simulated.Clear();
                simulatedFiles = null;
                neverRun.Clear();
            }

            // The methods of a file the simulation can run, in the file's order
            public IReadOnlyList<MethodDeclarationSyntax> Simulated(SyntaxTree tree)
            {
                if (!simulated.TryGetValue(tree, out var methods))
                {
                    var by = Basis();
                    var m = by.ModelOf(tree);
                    simulated[tree] = methods = tree.Declared<MethodDeclarationSyntax>()
                        .Where(d => by.SimulationMay(d.Body ?? (SyntaxNode)d.ExpressionBody ?? d)).ToList();
                }
                return methods;
            }

            // A lowerer for one pass, whose working state is its own.
            public Lowerer Planner() => new Lowerer(Basis());

            Lowerer Basis()
            {
                if (basis == null)
                {
                    basis = new Lowerer(Compilation, root, inProject, models: Models) { cancel = Cancel };
                    if (ahead) // What every expression of the simulated files is
                        basis.BindAhead(SimulatedFiles.SelectMany(CodeOf));
                }
                return basis;
            }
        }

        // The lowerer this one takes its studies from, which is asked for nothing but them: what it finds is what this
        // one would find itself.
        readonly Lowerer basis;

        Lowerer(Lowerer basis)
        {
            this.basis = basis;
            compilation = basis.compilation;
            host = basis.host;
            inProject = basis.inProject;
            SayCopies = basis.SayCopies;
            models = basis.models;
            trees = basis.trees;
            cancel = basis.cancel;
        }

        // What Reached finds, with what it leaves beside it for the study of who hears what.
        HashSet<ISymbol> TakeReached()
        {
            var reached = basis.ReachedOnce();
            Take(broadcasts, basis.broadcasts);
            Take(targetedSends, basis.targetedSends);
            Take(behaviorTrees, basis.behaviorTrees);
            behaviorTreesDiscovered = basis.behaviorTreesDiscovered;
            wiredPairs = basis.wiredPairs;
            return reached;
        }

        // What StudyData finds, with everything it worked out on the way.
        void TakeStudiedData()
        {
            ReachedOnce();
            basis.StudyData();
            dataHanding = basis.dataHanding;
            Take(dataChangedDirect, basis.dataChangedDirect);
            Take(dataMoved, basis.dataMoved);
            Take(dataSet, basis.dataSet);
            Take(dataReplaced, basis.dataReplaced);
            Take(twoNames, basis.twoNames);
            Take(dataShifted, basis.dataShifted);
            Take(dataArguments, basis.dataArguments);
            Take(dataParameters, basis.dataParameters);
            Take(dataEvents, basis.dataEvents);
            Take(dataTakenOut, basis.dataTakenOut);
            Take(collectionParameters, basis.collectionParameters);
            Take(familyWrites, basis.familyWrites);
            Take(foundLists, basis.foundLists);
            Take(foundAsked, basis.foundAsked);
        }

        static void Take<T>(HashSet<T> into, HashSet<T> from) => into.UnionWith(from);

        static void Take<TKey, TValue>(Dictionary<TKey, TValue> into, Dictionary<TKey, TValue> from)
        {
            foreach (var pair in from)
                into[pair.Key] = pair.Value;
        }
    }
}
