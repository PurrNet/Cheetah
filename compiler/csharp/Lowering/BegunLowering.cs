// The one lowering of a compile of Unity's. What the generator writes comes of the first half of it (the study: which
// lines are shown, what is asked of the player's screen), and what the analyzer says and writes of the whole. The
// generator begins it and waits for the study alone: the rest runs beside the compiler's own work, and the analyzer,
// asked last, takes what is done or waits for the end of it. Without it each reads the assembly from the start, one
// after the other, with the compile waiting for both.
//
// It begins before the generator's turn. The compiler runs a project's generators one after another on one thread,
// Unity's own among them, and in a big game ours waits seconds for its turn, with the machine's other threads idle.
// The game's files are shown to every generator at once, the first time any of them asks for them (its syntax
// provider), and that is where it begins (Early). Unity's file, which says the project's folder, is there at our turn
// alone: until then the folder is taken from where the files are, and a lowering begun by a folder that puts the files
// in another order than the real one is dropped for one that begins then.
//
// What is lowered is the game's files and the calls of its commands, which the generator writes too. The compilation
// the analyzer is handed has more: the generator's other files, which no lowering reads, and what other generators
// wrote. Of those, one that holds simulated code, or that the game's simulated code needs to compile, is read: Of
// says the lowering begun is of another game, and the analyzer lowers its own compilation as it is.
//
// An IDE's compile begins none: it hands a compilation to the generator at each key, and asks its analyzers rarely.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    sealed class BegunLowering
    {
        // By the first of the game's files, which the generator's compilation and the analyzer's both have
        static readonly ConditionalWeakTable<SyntaxTree, BegunLowering> begun = new ConditionalWeakTable<SyntaxTree, BegunLowering>();

        // Those begun before the generator's turn, by the compilation it will be handed
        static readonly ConditionalWeakTable<Compilation, Task<BegunLowering>> early = new ConditionalWeakTable<Compilation, Task<BegunLowering>>();

        readonly CancellationTokenSource stop;
        readonly Compilation game;
        readonly string root;
        readonly HashSet<SyntaxTree> files;
        readonly Task<bool> errors;
        readonly Task<LoweringResult> lowering;
        readonly TaskCompletionSource<object> studied = new TaskCompletionSource<object>(TaskCreationOptions.RunContinuationsAsynchronously);

        // Whether the generator takes anything of the study
        internal readonly bool Studies;

        // `game` is the generator's compilation with the commands' calls, `files` its own files, `study` what the generator
        // takes of the study, on the lowering's thread, which goes on after it; null for nothing
        internal BegunLowering(Compilation game, IEnumerable<SyntaxTree> files, HashSet<SyntaxTree> simulated, string root, Func<Lowerer, object> study, CancellationToken cancel)
        {
            this.game = game;
            this.root = root;
            Studies = study != null;
            stop = CancellationTokenSource.CreateLinkedTokenSource(cancel);
            this.files = new HashSet<SyntaxTree>(files);
            // C#'s own errors come first, and the lowering reads a compilation that binds (PurrAnalyzer.Analyze): asked
            // beside the lowering, whose answer is dropped where there are any
            errors = Beside(() => GameCode.HasSimulatedErrors(game, simulated, out _, stop.Token));
            lowering = Beside(() =>
            {
                try
                {
                    return Lowerer.Lower(game, root, true, null, new HashSet<string>(simulated.Select(tree => tree.FilePath ?? ""), StringComparer.Ordinal), null,
                        lowerer => studied.TrySetResult(study?.Invoke(lowerer)), stop.Token);
                }
                catch (Exception e)
                {
                    studied.TrySetException(e);
                    throw;
                }
            });
            // (one nobody asks for, of a compile that ended before its analyzers, is no crash)
            errors.ContinueWith(task => task.Exception, TaskContinuationOptions.OnlyOnFaulted);
            lowering.ContinueWith(task => task.Exception, TaskContinuationOptions.OnlyOnFaulted);
            studied.Task.ContinueWith(task => task.Exception, TaskContinuationOptions.OnlyOnFaulted);
        }

        Task<T> Beside<T>(Func<T> work) => Task.Factory.StartNew(work, stop.Token, TaskCreationOptions.LongRunning, TaskScheduler.Default);

        // Begins one before the generator's turn, on a thread of its own: `begin` is given the project's likely folder, and
        // gives none where the compile has nothing to lower. Once a compilation, however often it is asked
        internal static void Early(Compilation compilation, Func<string, BegunLowering> begin, CancellationToken cancel)
        {
            early.GetValue(compilation, of =>
            {
                var beginning = Task.Factory.StartNew(() => begin(UnityCompile.LikelyRoot(of)), cancel, TaskCreationOptions.LongRunning, TaskScheduler.Default);
                beginning.ContinueWith(task => task.Exception, TaskContinuationOptions.OnlyOnFaulted); // (begun again at the generator's turn, which says it)
                return beginning;
            });
        }

        // The generator's turn: the lowering that is the compile's, begun early or by `begin` now. `root` is the project's
        // folder by Unity's file, and `unity` whether there is one: any other compile has none, and what began early is
        // dropped. Null where there is nothing to lower
        internal static BegunLowering Begin(Compilation compilation, bool unity, string root, Func<string, BegunLowering> begin, CancellationToken cancel)
        {
            BegunLowering it = null;
            if (early.TryGetValue(compilation, out var beginning))
            {
                early.Remove(compilation);
                Task.WaitAny(new Task[] { beginning }, cancel);
                it = beginning.Status == TaskStatus.RanToCompletion ? beginning.Result : null;
                if (it != null && (!unity || !it.OrderedAs(root)))
                {
                    it.stop.Cancel();
                    it = null;
                }
            }
            if (!unity || (it ??= begin(root)) == null) return null;
            var first = compilation.SyntaxTrees.First();
            begun.Remove(first);
            begun.Add(first, it);
            return it;
        }

        // Whether the files are in the order they have from `project`: all a lowering takes from the folder
        bool OrderedAs(string project) =>
            project == root || Lowerer.InOrder(game.SyntaxTrees, project).SequenceEqual(Lowerer.InOrder(game.SyntaxTrees, root));

        // What `study` gave, once the lowering has come so far; what it threw is thrown
        internal object Studied(CancellationToken cancel)
        {
            return Ended(studied.Task, cancel);
        }

        // The lowering begun of this compilation, null where there is none or the compilation has code it didn't read.
        // Taken once
        internal static BegunLowering Of(Compilation compilation, HashSet<SyntaxTree> simulated)
        {
            var first = compilation.SyntaxTrees.FirstOrDefault();
            if (first == null || !begun.TryGetValue(first, out var it)) return null;
            begun.Remove(first);
            if (simulated.All(tree => it.files.Contains(tree) || Generator.Wrote(tree))) return it;
            it.stop.Cancel();
            return null;
        }

        // Whether the compilation has files of other generators, which could be what its code lacked
        internal bool WithOthers(Compilation compilation) => compilation.SyntaxTrees.Any(tree => !files.Contains(tree) && !Generator.Wrote(tree));

        // The lowering's end. Null where the game's C# has errors
        internal LoweringResult Result(CancellationToken cancel)
        {
            if (Ended(errors, cancel))
            {
                stop.Cancel();
                return null;
            }
            return Ended(lowering, cancel);
        }

        static T Ended<T>(Task<T> task, CancellationToken cancel)
        {
            Task.WaitAny(new Task[] { task }, cancel);
            return task.GetAwaiter().GetResult(); // (what it threw, as it was thrown)
        }
    }
}
