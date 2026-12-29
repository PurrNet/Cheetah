// A file's nodes, walked once. The lowering searches the assembly some fifty times (every class, every method, every
// assignment, the uses of a field), and in a big game a walk of every file is most of what a search costs: each reads
// the lists made here instead, whose order is DescendantNodes' own.

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    static class SyntaxNodes
    {
        // By the file. Kept for as long as something asks: an IDE has the files open for hours, and lowers now and then
        static readonly ConditionalWeakTable<SyntaxTree, Holder> lists = new ConditionalWeakTable<SyntaxTree, Holder>();

        static Lists Of(SyntaxTree tree) => lists.GetValue(tree, _ => new Holder()).Of(tree);

        sealed class Holder
        {
            readonly WeakReference<Lists> held = new WeakReference<Lists>(null);

            internal Lists Of(SyntaxTree tree)
            {
                if (held.TryGetTarget(out var found))
                    return found;
                lock (held)
                {
                    if (!held.TryGetTarget(out found))
                        held.SetTarget(found = new Lists(tree));
                    return found;
                }
            }
        }

        // `tree.GetRoot().DescendantNodes()`
        internal static SyntaxNode[] All(this SyntaxTree tree) => Of(tree).Nodes;

        // `tree.GetRoot().DescendantNodes().OfType<T>()`
        internal static T[] All<T>(this SyntaxTree tree) where T : SyntaxNode => Of(tree).OfType<T>().Nodes;

        // Those of one kind, by its number: for a form the analyzer's Roslyn has no class for
        internal static IEnumerable<SyntaxNode> OfKind(this SyntaxTree tree, int kind) => Of(tree).OfKind(kind);

        // `tree.GetRoot().DescendantNodes().Where(n => n is A || n is B)`
        internal static SyntaxNode[] AllOf<A, B>(this SyntaxTree tree) where A : SyntaxNode where B : SyntaxNode =>
            Of(tree).Any(typeof((A, B)), Of(Kinds<A>.Is, Kinds<B>.Is)).Nodes;

        internal static SyntaxNode[] AllOf<A, B, C>(this SyntaxTree tree) where A : SyntaxNode where B : SyntaxNode where C : SyntaxNode =>
            Of(tree).Any(typeof((A, B, C)), Of(Kinds<A>.Is, Kinds<B>.Is, Kinds<C>.Is)).Nodes;

        internal static SyntaxNode[] AllOf<A, B, C, D>(this SyntaxTree tree) where A : SyntaxNode where B : SyntaxNode where C : SyntaxNode where D : SyntaxNode =>
            Of(tree).Any(typeof((A, B, C, D)), Of(Kinds<A>.Is, Kinds<B>.Is, Kinds<C>.Is, Kinds<D>.Is)).Nodes;

        internal static SyntaxNode[] AllOf<A, B, C, D, E>(this SyntaxTree tree) where A : SyntaxNode where B : SyntaxNode where C : SyntaxNode where D : SyntaxNode where E : SyntaxNode =>
            Of(tree).Any(typeof((A, B, C, D, E)), Of(Kinds<A>.Is, Kinds<B>.Is, Kinds<C>.Is, Kinds<D>.Is, Kinds<E>.Is)).Nodes;

        static Func<int, SyntaxNode, bool> Of(params Func<int, SyntaxNode, bool>[] any) => (kind, node) => any.Any(one => one(kind, node));

        // Whether a kind's nodes are `T`s: each kind is one class's, so it is asked of the first node of it alone
        static class Kinds<T> where T : SyntaxNode
        {
            static readonly byte[] known = new byte[ushort.MaxValue + 1]; // 1 for no, 2 for yes

            internal static bool Is(int kind, SyntaxNode node)
            {
                if (known[kind] == 0)
                    known[kind] = node is T ? (byte)2 : (byte)1;
                return known[kind] == 2;
            }
        }

        // `tree.GetRoot().DescendantNodes(InTypes).OfType<T>()`: what a file and its types declare, and nothing inside a member
        internal static T[] Declared<T>(this SyntaxTree tree) where T : SyntaxNode => Of(tree).Declared<T>();

        // `node.DescendantNodes().OfType<T>()`
        internal static IEnumerable<T> Under<T>(this SyntaxNode node) where T : SyntaxNode => Of(node.SyntaxTree).Under<T>(node);

        // `node.DescendantNodes().Where(n => n is A || ...)`
        internal static IEnumerable<SyntaxNode> UnderOf<A, B, C, D>(this SyntaxNode node) where A : SyntaxNode where B : SyntaxNode where C : SyntaxNode where D : SyntaxNode =>
            Of(node.SyntaxTree).UnderAny(node, typeof((A, B, C, D)), Of(Kinds<A>.Is, Kinds<B>.Is, Kinds<C>.Is, Kinds<D>.Is));

        // The file's names spelled so, in its order
        internal static IReadOnlyList<SimpleNameSyntax> Named(this SyntaxTree tree, string name) =>
            Of(tree).Names.TryGetValue(name, out var found) ? found : (IReadOnlyList<SimpleNameSyntax>)Array.Empty<SimpleNameSyntax>();

        // ...and spelled as one of `spelled`
        internal static SimpleNameSyntax[] Named(this SyntaxTree tree, HashSet<string> spelled)
        {
            var names = Of(tree).Names;
            var lists = (spelled.Count < names.Count ? spelled.Where(names.ContainsKey) : names.Keys.Where(spelled.Contains)).Select(name => names[name]).ToList();
            var found = lists.SelectMany(list => list).ToArray();
            if (lists.Count > 1)
                Array.Sort(Array.ConvertAll(found, name => name.SpanStart), found);
            return found;
        }

        // Those of them in `node`, or that are it
        internal static ArraySegment<SimpleNameSyntax> In(this SimpleNameSyntax[] names, SyntaxNode node)
        {
            int from = FirstFrom(names, node.Span.Start);
            return new ArraySegment<SimpleNameSyntax>(names, from, FirstFrom(names, node.Span.End) - from);
        }

        static int FirstFrom(SimpleNameSyntax[] names, int start)
        {
            int low = 0, high = names.Length;
            while (low < high)
            {
                int middle = (low + high) / 2;
                if (names[middle].SpanStart < start) low = middle + 1;
                else high = middle;
            }
            return low;
        }

        // Every file's, and its words, read on all the machine's threads before they are asked for one by one. They are kept while the
        // answer is
        internal static object Read(IEnumerable<SyntaxTree> trees, CancellationToken cancel)
        {
            var kept = new ConcurrentBag<Lists>();
            Parallel.ForEach(trees, new ParallelOptions { CancellationToken = cancel }, tree =>
            {
                var of = Of(tree);
                of.Declared<SyntaxNode>();
                _ = of.Names;
                Lowerer.WordsOf(tree);
                kept.Add(of);
            });
            return kept;
        }

        internal static bool InTypes(SyntaxNode n) => n is CompilationUnitSyntax || n is BaseNamespaceDeclarationSyntax || n is TypeDeclarationSyntax;

        sealed class Lists
        {
            internal readonly SyntaxNode[] Nodes;
            readonly SyntaxNode root;
            readonly int[] after; // Where what is under each node ends
            readonly Dictionary<int, List<int>> kinds = new Dictionary<int, List<int>>(); // The places of each kind's nodes: a search looks at no other
            readonly ConcurrentDictionary<Type, object> ofType = new ConcurrentDictionary<Type, object>();
            readonly ConcurrentDictionary<Type, object> declared = new ConcurrentDictionary<Type, object>();

            internal Lists(SyntaxTree tree)
            {
                root = tree.GetRoot();
                Nodes = root.DescendantNodes().ToArray();
                after = new int[Nodes.Length];
                var open = new Stack<int>();
                for (int i = 0; i < Nodes.Length; i++)
                {
                    for (var parent = Nodes[i].Parent; open.Count > 0 && !ReferenceEquals(Nodes[open.Peek()], parent);)
                        after[open.Pop()] = i;
                    open.Push(i);
                    if (!kinds.TryGetValue(Nodes[i].RawKind, out var places))
                        kinds[Nodes[i].RawKind] = places = new List<int>();
                    places.Add(i);
                }
                while (open.Count > 0)
                    after[open.Pop()] = Nodes.Length;
            }

            internal IEnumerable<SyntaxNode> OfKind(int kind) => kinds.TryGetValue(kind, out var places) ? places.Select(at => Nodes[at]) : Array.Empty<SyntaxNode>();

            internal Typed<T> OfType<T>() where T : SyntaxNode => (Typed<T>)ofType.GetOrAdd(typeof(T), _ =>
            {
                var at = Places(Kinds<T>.Is);
                return new Typed<T>(Array.ConvertAll(at, i => (T)Nodes[i]), at);
            });

            internal Typed<SyntaxNode> Any(Type of, Func<int, SyntaxNode, bool> any) => (Typed<SyntaxNode>)ofType.GetOrAdd(of, _ =>
            {
                var at = Places(any);
                return new Typed<SyntaxNode>(Array.ConvertAll(at, i => Nodes[i]), at);
            });

            // Each name the file has, with the nodes that spell it
            internal Dictionary<string, List<SimpleNameSyntax>> Names => LazyInitializer.EnsureInitialized(ref names, () =>
            {
                var by = new Dictionary<string, List<SimpleNameSyntax>>(StringComparer.Ordinal);
                foreach (var name in OfType<SimpleNameSyntax>().Nodes)
                {
                    if (!by.TryGetValue(name.Identifier.ValueText, out var spelled))
                        by[name.Identifier.ValueText] = spelled = new List<SimpleNameSyntax>();
                    spelled.Add(name);
                }
                return by;
            });
            Dictionary<string, List<SimpleNameSyntax>> names;

            // The places of the nodes of some kinds, in the file's order
            int[] Places(Func<int, SyntaxNode, bool> any)
            {
                var lists = kinds.Where(kind => any(kind.Key, Nodes[kind.Value[0]])).Select(kind => kind.Value).ToList();
                var at = new int[lists.Sum(list => list.Count)];
                int count = 0;
                foreach (var list in lists)
                {
                    list.CopyTo(at, count);
                    count += list.Count;
                }
                if (lists.Count > 1)
                    Array.Sort(at);
                return at;
            }

            internal T[] Declared<T>() where T : SyntaxNode => (T[])declared.GetOrAdd(typeof(T), _ =>
            {
                if (typeof(T) != typeof(SyntaxNode))
                    return Declared<SyntaxNode>().OfType<T>().ToArray();
                var found = new List<SyntaxNode>();
                for (int i = 0; i < Nodes.Length; i = InTypes(Nodes[i]) ? i + 1 : after[i])
                    found.Add(Nodes[i]);
                return found.ToArray();
            });

            internal IEnumerable<T> Under<T>(SyntaxNode node) where T : SyntaxNode => Under(node, OfType<T>()) ?? node.DescendantNodes().OfType<T>();

            internal IEnumerable<SyntaxNode> UnderAny(SyntaxNode node, Type of, Func<int, SyntaxNode, bool> any) =>
                Under(node, Any(of, any)) ?? node.DescendantNodes().Where(n => any(n.RawKind, n));

            // Null for a node that isn't among the file's (one of its trivia's)
            IEnumerable<T> Under<T>(SyntaxNode node, Typed<T> of) where T : SyntaxNode
            {
                if (ReferenceEquals(node, root))
                    return of.Nodes;
                int at = At(node);
                if (at < 0)
                    return null;
                int from = FirstFrom(of.At, at + 1);
                return new ArraySegment<T>(of.Nodes, from, FirstFrom(of.At, after[at]) - from);
            }

            // The nodes are in the order of where they begin: one of those that begin where it does
            int At(SyntaxNode node)
            {
                int start = node.FullSpan.Start, low = 0, high = Nodes.Length;
                while (low < high)
                {
                    int middle = (low + high) / 2;
                    if (Nodes[middle].FullSpan.Start < start) low = middle + 1;
                    else high = middle;
                }
                for (; low < Nodes.Length && Nodes[low].FullSpan.Start == start; low++)
                    if (ReferenceEquals(Nodes[low], node))
                        return low;
                return -1;
            }

            static int FirstFrom(int[] at, int least)
            {
                int found = Array.BinarySearch(at, least);
                return found < 0 ? ~found : found;
            }
        }

        sealed class Typed<T>
        {
            internal readonly T[] Nodes;
            internal readonly int[] At; // The place of each among the file's

            internal Typed(T[] nodes, int[] at) => (Nodes, At) = (nodes, at);
        }
    }
}
