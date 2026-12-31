// A simulated identity: a component of the simulation and the code that runs for the entities that have it, written
// as a Unity developer writes a MonoBehaviour. It is only a spelling: each method the simulation calls ([Simulate],
// [On<T>], [View], [Command]) lowers to the Purr system, handler, view or command a static method would have been, and
// nothing here runs as C# in lowered code. What Unity's own Component gives (GetComponent<T>(), TryGetComponent,
// transform, gameObject, Destroy) is read by the lowering the same way:

using System;
using System.Collections;
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah
{
    // (Its members: PurrNet.Cheetah.Identity.Members.cs, which Godot's bases have too)
    /// <summary>
    /// The base of a script that runs in the match. Its fields are kept the same on every machine, and its
    /// <c>[Simulate]</c>, <c>[On&lt;T&gt;]</c> and <c>[Command]</c> methods run in the match. Its <c>[View]</c> methods
    /// show it on this machine.
    /// </summary>
    public abstract partial class SimulatedIdentity : MonoBehaviour, IComponent
    {
    }

    // What FindAll<T>() gives: the entities that have a T. In the simulation's code a query, each row a typed handle.
    // In plain C#, for T a component struct, this frame's rows as the frame shows them (a float blended as a view sees
    // it), read-only: Count, this[i], Entity(i) and a foreach, none of which makes anything for the GC. It is good
    // until the next frame: one kept longer throws when read.
    /// <summary>
    /// What <c>FindAll&lt;T&gt;()</c> gives: every entity that has a <typeparamref name="T"/>. In plain C# it holds
    /// this frame's values, read-only, so don't keep it for the next frame.
    /// </summary>
    public readonly struct Found<T> : IEnumerable<T>
    {
        readonly FoundReader<T> reader;
        readonly int count;
        readonly int frame;

        internal Found(FoundReader<T> reader, int count, int frame)
        {
            this.reader = reader;
            this.count = count;
            this.frame = frame;
        }

        /// <summary>Requires the loop to use an index: a <c>foreach</c> over it is an error where it can't.</summary>
        public Found<T> Indexed() => this;

        /// <summary>
        /// Runs the <c>foreach</c> on several threads. It's an error if one row's code changes something another row's
        /// could use. Simulated code only.
        /// </summary>
        public IEnumerable<T> Parallel() => throw PlainCSharp.Simulated("FindAll<T>().Parallel");

        /// <summary>How many entities have a <typeparamref name="T"/> this frame.</summary>
        public int Count => count;

        /// <summary>The <typeparamref name="T"/> of row <paramref name="i"/>.</summary>
        public T this[int i] => reader != null ? reader.Row(i, frame) : throw new ArgumentOutOfRangeException(nameof(i));

        /// <summary>The entity of row <paramref name="i"/>.</summary>
        public Entity Entity(int i) => reader != null ? reader.EntityAt(i, frame) : throw new ArgumentOutOfRangeException(nameof(i));

        /// <summary>What <c>Read</c> calls with the rows.</summary>
        public delegate void ReadAction(ReadOnlySpan<T> rows);

        /// <summary>Visit this frame's rows once. Finish reading them before returning, including any jobs.</summary>
        public void Read(ReadAction visit)
        {
            if (visit == null) throw new ArgumentNullException(nameof(visit));
            if (reader == null) visit(ReadOnlySpan<T>.Empty);
            else reader.Read(frame, count, visit);
        }

        /// <summary>Copy into the first Count elements. Pass a slice to start at an offset.</summary>
        public int CopyTo(Span<T> destination)
        {
            CheckLength(destination.Length);
            reader?.Copy(frame, count, destination);
            return count;
        }

        /// <summary>
        /// Writes what <paramref name="select"/> picks from each row to the array, in order. Returns how many it wrote.
        /// </summary>
        public int CopyTo<U>(U[] destination, Func<T, U> select) => CopyTo(destination.AsSpan(), select);

        /// <summary>Project into caller-owned storage in row order. Returns the number of elements written.</summary>
        public int CopyTo<U>(Span<U> destination, Func<T, U> select)
        {
            if (select == null) throw new ArgumentNullException(nameof(select));
            CheckLength(destination.Length);
            reader?.Project(frame, count, destination, select);
            return count;
        }

        void CheckLength(int length)
        {
            if (length < count) throw new ArgumentException($"FindAll<{typeof(T).Name}>().CopyTo needs room for {count} rows. Pass a larger destination.", "destination");
        }

        /// <summary>Loops over the rows. It allocates nothing.</summary>
        public Enumerator GetEnumerator() => new Enumerator(this);
        IEnumerator<T> IEnumerable<T>.GetEnumerator() => GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();

        /// <summary>What a <c>foreach</c> over the rows uses.</summary>
        public struct Enumerator : IEnumerator<T>
        {
            readonly Found<T> found;
            int at;

            internal Enumerator(Found<T> found)
            {
                this.found = found;
                at = -1;
            }

            /// <summary>Goes to the next row. False after the last one.</summary>
            public bool MoveNext() => ++at < found.count;

            /// <summary>The current row.</summary>
            public T Current => found[at];
            object IEnumerator.Current => Current;

            /// <summary>Goes back to before the first row.</summary>
            public void Reset() => at = -1;

            /// <summary>Does nothing: there is nothing to free.</summary>
            public void Dispose() { }
        }
    }

    // The weaver records the exact delegate for a simple field load at its construction.
    // In particular a conditional choice of selectors must still honor the one actually passed.
    [System.ComponentModel.EditorBrowsable(System.ComponentModel.EditorBrowsableState.Never)]
    public static class FoundFields
    {
        static readonly System.Runtime.CompilerServices.ConditionalWeakTable<Delegate, string> Fields = new System.Runtime.CompilerServices.ConditionalWeakTable<Delegate, string>();
        public static void Register(Delegate selector, string field) => Fields.Add(selector, field);
        internal static string Field(Delegate selector) => Fields.TryGetValue(selector, out var field) ? field : null;
    }

    // What reads a Found's rows in plain C#: the package's runtime's (PurrNet.Cheetah.Unity.PurrFound), made once a
    // type. This assembly doesn't know the runtime, which sets Rows as a program starts.
    internal abstract class FoundReader<T>
    {
        internal abstract T Row(int i, int frame);
        internal abstract Entity EntityAt(int i, int frame);
        internal abstract void Read(int frame, int count, Found<T>.ReadAction visit);
        internal abstract void Copy(int frame, int count, Span<T> destination);
        internal abstract void Project<U>(int frame, int count, Span<U> destination, Func<T, U> select);
    }

    internal abstract class FoundRows
    {
        // Set by the runtime; null outside Unity's Play
        internal static FoundRows Rows;

        // FindAll<T>() in plain C#: how many rows, the frame they are of, and what reads them (null and 0 for none)
        internal abstract FoundReader<T> Find<T>(out int count, out int frame);

        internal static Found<T> Of<T>()
        {
            if (typeof(SimulatedIdentity).IsAssignableFrom(typeof(T)))
            {
                throw new InvalidOperationException(
                    $"FindAll<{typeof(T).Name}>() only works in simulated code ([Simulate], [On<T>], a static [View, Native]). " +
                    $"In plain C#, use FindObjectsByType<{typeof(T).Name}>(FindObjectsSortMode.None).");
            }
            if (!typeof(T).IsValueType || !typeof(IComponent).IsAssignableFrom(typeof(T)))
            {
                throw new InvalidOperationException(
                    $"FindAll<{typeof(T).Name}>() needs a component. {typeof(T).Name} must be a struct that implements IComponent.");
            }
            return ViewRows<T>();
        }

        // A woven static view can also iterate the entities of a body or animator. It reads
        // only the handles, never a row as a Unity object. Public FindAll still requires a struct.
        internal static Found<T> ViewRows<T>()
        {
            var rows = Rows;
            if (rows == null) return default;
            var reader = rows.Find<T>(out var count, out var frame);
            return new Found<T>(reader, count, frame);
        }
    }
}
