// The objects plain C# is handed of what the match keeps in the game's own classes: a state of a class for each
// (`Mood mood = new Calm();`), an item (`Item held;`), and those a list, an array, a map or a struct has.
//
// The match has no objects. One class is a struct of its fields, and a class with others under it or beside it (its
// family) one struct of all their fields, with a number first that says which class it is, 0 for null: the schema names
// each number by its class (a field's `kinds`), so a build that numbers them otherwise is read right.
//
// An object is made once and filled where it is from then on, while the match has the same class there, as a List is: so
// a value read each frame makes nothing new, and what a HUD keeps goes on showing the match. It is made with no code of
// the game's run, neither its constructor nor its fields' initializers, since every field is then the match's.
//
// Beside them, what the match keeps in a struct of its own for .NET's: Queue<T>, Stack<T>, T[,] and T[,,].

using System;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.CompilerServices;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine.Scripting;

namespace PurrNet.Cheetah.Unity
{
    // One class of the game's as the match lays its fields out, by the names of its fields and of those of each class
    // above it
    internal sealed unsafe class PurrObject
    {
        // Any object, read as one of these: where its own fields start
        sealed class Start
        {
#pragma warning disable 0649 // Never assigned: another object's, read through it
            internal byte Data;
#pragma warning restore 0649
        }

        static readonly int first = UnsafeUtility.GetFieldOffset(typeof(Start).GetField(nameof(Start.Data), BindingFlags.Instance | BindingFlags.NonPublic));

        internal readonly Type Type;
        readonly int[] copies;
        readonly PurrHeld[] held;
        readonly int size;

        // `index`: the schema's type of its values
        internal PurrObject(Type type, PurrSchema schema, int index)
        {
            Type = type;
            size = (int)(schema.Type(index)?.size ?? 0u);
            var holding = new List<PurrHeld>();
            copies = PurrLayout.Plan(type, schema, index, false, null, holding);
            held = holding.ToArray();
        }

        // Where a field of a class is, from where its object's fields start (UnsafeUtility.GetFieldOffset may count what
        // is before them)
        internal static int Offset(FieldInfo field) => UnsafeUtility.GetFieldOffset(field) - (field.DeclaringType.IsValueType ? 0 : first);

        static ref byte Fields(object one) => ref UnsafeUtility.As<object, Start>(ref one).Data;

        internal object Made() => RuntimeHelpers.GetUninitializedObject(Type);

        internal void Read(object one, byte* at, PurrPacket packet, PurrRunner runner)
        {
            fixed (byte* into = &Fields(one))
            {
                PurrLayout.Copy(copies, at, (uint)size, into);
                PurrHeld.ReadAll(held, into, at, (uint)size, packet, runner);
            }
        }

        internal void Write(object one, byte* at, PurrLocalWriter writer)
        {
            fixed (byte* from = &Fields(one))
            {
                PurrLayout.Put(copies, from, at, (uint)size, writer);
                foreach (var h in held) h.Put(from, at, (uint)size, writer);
            }
        }

        internal bool Same(object a, object b)
        {
            fixed (byte* one = &Fields(a))
            fixed (byte* two = &Fields(b)) return PurrLayout.Changed(copies, null, held, one, two) == null;
        }
    }

    // An object of a class with none under it, which the match always has one of: `new Item()`'s fields, or zeros
    internal sealed unsafe class PurrObjectOfCodec<T> : PurrCodec<T> where T : class
    {
        readonly PurrObject one;

        [Preserve]
        public PurrObjectOfCodec(PurrObject one, int size)
        {
            this.one = one;
            Size = size;
        }

        internal override T Read(byte* at, PurrPacket packet, PurrRunner runner, T had)
        {
            if (at == null) return null;
            var value = had ?? (T)one.Made();
            one.Read(value, at, packet, runner);
            return value;
        }

        internal override T Begin(byte* at, PurrPacket packet, T had) => had ?? (T)one.Made();

        internal override T Mine(T had, T kept) => ReferenceEquals(had, kept) ? had : null;

        internal override void Write(in T value, byte* at, PurrLocalWriter writer, int offset)
        {
            UnsafeUtility.MemClear(at, Size);
            if (value != null) one.Write(value, at, writer);
        }

        internal override bool Same(in T a, in T b) => ReferenceEquals(a, b) || (a != null && b != null && one.Same(a, b));
    }

    // An object of a family: of the class the value's number says, null for 0 and for a class this C# hasn't
    internal sealed unsafe class PurrFamilyCodec<T> : PurrCodec<T> where T : class
    {
        readonly PurrObject[] classes; // By the match's number. null: none of this C#'s, nor one a T can be
        readonly int kind;             // Where the number is

        [Preserve]
        public PurrFamilyCodec(PurrObject[] classes, int kind, int size)
        {
            this.classes = classes;
            this.kind = kind;
            Size = size;
        }

        internal override T Read(byte* at, PurrPacket packet, PurrRunner runner, T had)
        {
            var value = at != null ? Begin(at, packet, had) : null;
            if (value != null) classes[*(uint*)(at + kind)].Read(value, at, packet, runner);
            return value;
        }

        internal override T Begin(byte* at, PurrPacket packet, T had)
        {
            var number = *(uint*)(at + kind);
            var one = number < (uint)classes.Length ? classes[number] : null;
            return one == null ? null : had != null && had.GetType() == one.Type ? had : (T)one.Made();
        }

        internal override T Mine(T had, T kept) => ReferenceEquals(had, kept) ? had : null;

        internal override void Write(in T value, byte* at, PurrLocalWriter writer, int offset)
        {
            UnsafeUtility.MemClear(at, Size);
            if (value == null) return;
            var number = Number(value);
            if (number == 0) return;
            classes[number].Write(value, at, writer);
            *(int*)(at + kind) = number;
        }

        int Number(T value)
        {
            var type = value.GetType();
            for (var i = 1; i < classes.Length; i++)
            {
                if (classes[i] != null && classes[i].Type == type) return i;
            }
            return 0;
        }

        internal override bool Same(in T a, in T b) =>
            ReferenceEquals(a, b) || (a != null && b != null && a.GetType() == b.GetType() && Number(a) is var n && n > 0 && classes[n].Same(a, b));
    }

    internal static class PurrObjects
    {
        // Whether the match keeps a `cs` as a struct with its items in a list: a queue, a stack, a T[,], a T[,,]
        internal static bool HasItems(Type cs)
        {
            if (cs.IsArray) return cs.GetArrayRank() > 1;
            var generic = cs.IsGenericType ? cs.GetGenericTypeDefinition() : null;
            return generic == typeof(Queue<>) || generic == typeof(Stack<>);
        }

        // What reads `cs`, one of the game's classes or .NET's own, from a struct of the match's: null for any other type
        internal static object Codec(Type cs, PurrSchema schema, PurrSchemaShape shape)
        {
            var laid = schema.Type(shape.@ref);
            if (laid == null) return null;
            if (cs.IsArray) return Grid(cs, schema, shape, laid);
            var generic = cs.IsGenericType ? cs.GetGenericTypeDefinition() : null;
            if (generic == typeof(Queue<>) || generic == typeof(Stack<>))
            {
                var items = laid.Field("items");
                var head = laid.Field("head");
                if (items == null || (generic == typeof(Queue<>)) != (head != null)) return null;
                var item = cs.GetGenericArguments()[0];
                var inner = PurrCodecs.Make(item, schema, schema.Shape(items.shape)?.item ?? -1);
                if (inner == null) return null;
                return head != null
                    ? Activator.CreateInstance(typeof(PurrQueueCodec<>).MakeGenericType(item), inner, (int)items.offset, (int)head.offset, (int)shape.size)
                    : Activator.CreateInstance(typeof(PurrStackCodec<>).MakeGenericType(item), inner, (int)items.offset, (int)shape.size);
            }
            // (one of .NET's or of Unity's isn't the game's to be made of its fields)
            if (generic != null || cs.Assembly == typeof(object).Assembly || typeof(UnityEngine.Object).IsAssignableFrom(cs) || typeof(Delegate).IsAssignableFrom(cs)) return null;
            var kind = Array.Find(laid.fields, field => field.kinds >= 0);
            if (kind == null)
            {
                return cs.IsAbstract || cs.IsInterface ? null
                    : Activator.CreateInstance(typeof(PurrObjectOfCodec<>).MakeGenericType(cs), new PurrObject(cs, schema, shape.@ref), (int)shape.size);
            }
            if ((uint)kind.kinds >= (uint)schema.enums.Length) return null;
            var names = schema.enums[kind.kinds];
            var classes = new PurrObject[names.members.Length];
            for (var i = 0; i < names.members.Length; i++)
            {
                var made = names.values[i] > 0 ? OfFamily(cs, names.members[i]) : null;
                if (made != null && !made.IsAbstract && names.values[i] < classes.Length)
                    classes[names.values[i]] = new PurrObject(made, schema, shape.@ref);
            }
            return Activator.CreateInstance(typeof(PurrFamilyCodec<>).MakeGenericType(cs), classes, (int)kind.offset, (int)shape.size);
        }

        // Whether two queues, or two stacks, hold the same in the same order
        internal static bool InOrder<E>(IReadOnlyCollection<E> a, IReadOnlyCollection<E> b, PurrCodec<E> of)
        {
            if ((a?.Count ?? 0) != (b?.Count ?? 0)) return false;
            if (a == null || b == null) return true;
            using var one = a.GetEnumerator();
            using var two = b.GetEnumerator();
            while (one.MoveNext() && two.MoveNext())
            {
                if (!of.Same(one.Current, two.Current)) return false;
            }
            return true;
        }

        // The class of the object at `at`, a `laid`, where C# has a `cs`: null for none, and for a class this C# hasn't
        internal static unsafe Type Class(Type cs, PurrSchema schema, PurrSchemaType laid, byte* at)
        {
            var kind = Array.Find(laid.fields, field => field.kinds >= 0);
            if (kind == null || (uint)kind.kinds >= (uint)schema.enums.Length) return cs;
            var names = schema.enums[kind.kinds];
            var number = *(int*)(at + kind.offset);
            var i = number != 0 ? Array.IndexOf(names.values, number) : -1;
            return i >= 0 && i < names.members.Length ? OfFamily(cs, names.members[i]) : null;
        }

        // ...and the other way: the number `names` has for a class, 0 for none
        internal static int Number(PurrSchemaEnum names, Type of)
        {
            var name = of.FullName?.Replace('+', '.');
            var i = Array.IndexOf(names.members, name);
            return i >= 0 && i < names.values.Length ? names.values[i] : 0;
        }

        // The class of a family the match names `name`: of the assembly `cs` is in, or of one that refers to it
        static Type OfFamily(Type cs, string name)
        {
            var found = Named(cs.Assembly, name);
            if (found != null && cs.IsAssignableFrom(found)) return found;
            // (Unity warns that assemblies a reload of the scripts unloaded can be among them: their classes aren't of this `cs`, which was reloaded with them)
#pragma warning disable UAC0005
            foreach (var assembly in AppDomain.CurrentDomain.GetAssemblies())
#pragma warning restore UAC0005
            {
                found = assembly == cs.Assembly ? null : Named(assembly, name);
                if (found != null && cs.IsAssignableFrom(found)) return found;
            }
            return null;
        }

        // A class as the match names it, with a '.' before one that is inside another where .NET has a '+'
        static Type Named(Assembly assembly, string name)
        {
            for (var at = name.Length; ;)
            {
                var found = assembly.GetType(name);
                if (found != null || (at = name.LastIndexOf('.', at - 1)) <= 0) return found;
                name = name.Substring(0, at) + "+" + name.Substring(at + 1);
            }
        }

        static object Grid(Type cs, PurrSchema schema, PurrSchemaShape shape, PurrSchemaType laid)
        {
            var rank = cs.GetArrayRank();
            var items = laid.Field("items");
            if (rank < 2 || rank > 3 || items == null) return null;
            var lengths = new int[rank];
            for (var i = 0; i < rank; i++)
            {
                var length = laid.Field("length" + i);
                if (length == null) return null;
                lengths[i] = (int)length.offset;
            }
            if (laid.Field("length" + rank) != null) return null;
            var item = cs.GetElementType();
            var inner = PurrCodecs.Make(item, schema, schema.Shape(items.shape)?.item ?? -1);
            return inner == null ? null
                : Activator.CreateInstance((rank == 2 ? typeof(PurrGridCodec<>) : typeof(PurrCubeCodec<>)).MakeGenericType(item), inner, (int)items.offset, lengths, (int)shape.size);
        }
    }

    // Values side by side in one list of the match's
    internal unsafe struct PurrItems<E>
    {
        internal readonly PurrCodec<E> Inner;
        readonly int place; // The list's, in the struct that has it

        internal PurrItems(PurrCodec<E> inner, int place)
        {
            Inner = inner;
            this.place = place;
        }

        internal byte* At(byte* at, PurrPacket packet, out int count)
        {
            count = 0;
            var items = packet != null && at != null ? (byte*)packet.List(((PurrText*)(at + place))->handle, (uint)Inner.Size, out count) : null;
            if (items == null) count = 0;
            return items;
        }

        // `count` of them into `at`, each said by `item`
        internal void Write(byte* at, int count, Func<int, E> item, PurrLocalWriter writer)
        {
            var each = Inner.Size;
            if (count == 0 || each > 4096) return; // An element bigger than any Purr makes a list of
            var handle = writer.Reserve(count * each, out var from);
            var one = stackalloc byte[each];
            for (var i = 0; i < count; i++)
            {
                for (var b = 0; b < each; b++) one[b] = 0;
                Inner.Write(item(i), one, writer, -1);
                // Where the list's bytes are once the element's own text and containers are written
                UnsafeUtility.MemCpy(writer.HeldAt(from + i * each), one, each);
            }
            *(uint*)(at + place) = handle;
        }
    }

    // A queue: a list, and how many of its first are taken already
    internal sealed unsafe class PurrQueueCodec<E> : PurrCodec<Queue<E>>
    {
        readonly PurrItems<E> items;
        readonly int head;
        readonly List<E> before = new List<E>(); // What the queue had, while a read makes it again

        [Preserve]
        public PurrQueueCodec(PurrCodec<E> inner, int items, int head, int size)
        {
            this.items = new PurrItems<E>(inner, items);
            this.head = head;
            Size = size;
        }

        internal override Queue<E> Read(byte* at, PurrPacket packet, PurrRunner runner, Queue<E> had)
        {
            var from = items.At(at, packet, out var count);
            var queue = had ?? new Queue<E>();
            var start = before.Count;
            if (!items.Inner.Direct) foreach (var item in queue) before.Add(item);
            queue.Clear();
            var each = items.Inner.Size;
            for (var i = count > 0 ? Math.Max(0, *(int*)(at + head)) : 0; i < count; i++)
            {
                var place = start + queue.Count;
                queue.Enqueue(items.Inner.Read(from + (long)i * each, packet, runner, place < before.Count ? before[place] : default));
            }
            before.RemoveRange(start, before.Count - start);
            return queue;
        }

        internal override Queue<E> Begin(byte* at, PurrPacket packet, Queue<E> had) => had ?? new Queue<E>();

        internal override Queue<E> Mine(Queue<E> had, Queue<E> kept)
        {
            if (!ReferenceEquals(had, kept)) had?.Clear();
            return had;
        }

        internal override void Write(in Queue<E> value, byte* at, PurrLocalWriter writer, int offset)
        {
            UnsafeUtility.MemClear(at, Size);
            if (value == null) return;
            var all = value.ToArray();
            items.Write(at, all.Length, i => all[i], writer);
        }

        internal override bool Same(in Queue<E> a, in Queue<E> b) => PurrObjects.InOrder(a, b, items.Inner);
    }

    // A stack: a list, its last the one on top
    internal sealed unsafe class PurrStackCodec<E> : PurrCodec<Stack<E>>
    {
        readonly PurrItems<E> items;
        readonly List<E> before = new List<E>(); // What the stack had from its top, while a read makes it again

        [Preserve]
        public PurrStackCodec(PurrCodec<E> inner, int items, int size)
        {
            this.items = new PurrItems<E>(inner, items);
            Size = size;
        }

        internal override Stack<E> Read(byte* at, PurrPacket packet, PurrRunner runner, Stack<E> had)
        {
            var from = items.At(at, packet, out var count);
            var stack = had ?? new Stack<E>();
            var start = before.Count;
            if (!items.Inner.Direct) foreach (var item in stack) before.Add(item);
            stack.Clear();
            var each = items.Inner.Size;
            for (var i = 0; i < count; i++)
            {
                var place = before.Count - 1 - i; // The bottom one first
                stack.Push(items.Inner.Read(from + (long)i * each, packet, runner, place >= start ? before[place] : default));
            }
            before.RemoveRange(start, before.Count - start);
            return stack;
        }

        internal override Stack<E> Begin(byte* at, PurrPacket packet, Stack<E> had) => had ?? new Stack<E>();

        internal override Stack<E> Mine(Stack<E> had, Stack<E> kept)
        {
            if (!ReferenceEquals(had, kept)) had?.Clear();
            return had;
        }

        internal override void Write(in Stack<E> value, byte* at, PurrLocalWriter writer, int offset)
        {
            UnsafeUtility.MemClear(at, Size);
            if (value == null) return;
            var all = value.ToArray(); // From the top
            items.Write(at, all.Length, i => all[all.Length - 1 - i], writer);
        }

        internal override bool Same(in Stack<E> a, in Stack<E> b) => PurrObjects.InOrder(a, b, items.Inner);
    }

    // T[,]: its values row by row in one list, and its two lengths
    internal sealed unsafe class PurrGridCodec<E> : PurrCodec<E[,]>
    {
        readonly PurrItems<E> items;
        readonly int[] lengths;

        [Preserve]
        public PurrGridCodec(PurrCodec<E> inner, int items, int[] lengths, int size)
        {
            this.items = new PurrItems<E>(inner, items);
            this.lengths = lengths;
            Size = size;
        }

        internal override E[,] Begin(byte* at, PurrPacket packet, E[,] had)
        {
            items.At(at, packet, out var count);
            var a = count > 0 ? *(int*)(at + lengths[0]) : 0;
            var b = count > 0 ? *(int*)(at + lengths[1]) : 0;
            if (a < 0 || b < 0 || (long)a * b != count) a = b = 0;
            return had != null && had.GetLength(0) == a && had.GetLength(1) == b ? had : new E[a, b];
        }

        internal override E[,] Read(byte* at, PurrPacket packet, PurrRunner runner, E[,] had)
        {
            var from = items.At(at, packet, out _);
            var grid = Begin(at, packet, had);
            int a = grid.GetLength(0), b = grid.GetLength(1);
            var each = items.Inner.Size;
            for (var i = 0; i < a; i++)
            for (var j = 0; j < b; j++, from += each) grid[i, j] = items.Inner.Read(from, packet, runner, grid[i, j]);
            return grid;
        }

        internal override E[,] Mine(E[,] had, E[,] kept) => ReferenceEquals(had, kept) ? had : null;

        internal override void Write(in E[,] value, byte* at, PurrLocalWriter writer, int offset)
        {
            UnsafeUtility.MemClear(at, Size);
            if (value == null) return;
            var grid = value;
            var b = grid.GetLength(1);
            items.Write(at, grid.Length, i => grid[i / b, i % b], writer);
            *(int*)(at + lengths[0]) = grid.GetLength(0);
            *(int*)(at + lengths[1]) = b;
        }

        internal override bool Same(in E[,] a, in E[,] b)
        {
            if (a == null || b == null) return (a?.Length ?? 0) == (b?.Length ?? 0);
            if (a.GetLength(0) != b.GetLength(0) || a.GetLength(1) != b.GetLength(1)) return false;
            for (var i = 0; i < a.GetLength(0); i++)
            for (var j = 0; j < a.GetLength(1); j++)
            {
                if (!items.Inner.Same(a[i, j], b[i, j])) return false;
            }
            return true;
        }
    }

    // ...and T[,,]
    internal sealed unsafe class PurrCubeCodec<E> : PurrCodec<E[,,]>
    {
        readonly PurrItems<E> items;
        readonly int[] lengths;

        [Preserve]
        public PurrCubeCodec(PurrCodec<E> inner, int items, int[] lengths, int size)
        {
            this.items = new PurrItems<E>(inner, items);
            this.lengths = lengths;
            Size = size;
        }

        internal override E[,,] Begin(byte* at, PurrPacket packet, E[,,] had)
        {
            items.At(at, packet, out var count);
            var a = count > 0 ? *(int*)(at + lengths[0]) : 0;
            var b = count > 0 ? *(int*)(at + lengths[1]) : 0;
            var c = count > 0 ? *(int*)(at + lengths[2]) : 0;
            if (a < 0 || b < 0 || c < 0 || (double)a * b * c != count) a = b = c = 0;
            return had != null && had.GetLength(0) == a && had.GetLength(1) == b && had.GetLength(2) == c ? had : new E[a, b, c];
        }

        internal override E[,,] Read(byte* at, PurrPacket packet, PurrRunner runner, E[,,] had)
        {
            var from = items.At(at, packet, out _);
            var cube = Begin(at, packet, had);
            int a = cube.GetLength(0), b = cube.GetLength(1), c = cube.GetLength(2);
            var each = items.Inner.Size;
            for (var i = 0; i < a; i++)
            for (var j = 0; j < b; j++)
            for (var k = 0; k < c; k++, from += each) cube[i, j, k] = items.Inner.Read(from, packet, runner, cube[i, j, k]);
            return cube;
        }

        internal override E[,,] Mine(E[,,] had, E[,,] kept) => ReferenceEquals(had, kept) ? had : null;

        internal override void Write(in E[,,] value, byte* at, PurrLocalWriter writer, int offset)
        {
            UnsafeUtility.MemClear(at, Size);
            if (value == null) return;
            var cube = value;
            int b = cube.GetLength(1), c = cube.GetLength(2);
            items.Write(at, cube.Length, i => cube[i / (b * c), i / c % b, i % c], writer);
            for (var i = 0; i < 3; i++) *(int*)(at + lengths[i]) = cube.GetLength(i);
        }

        internal override bool Same(in E[,,] a, in E[,,] b)
        {
            if (a == null || b == null) return (a?.Length ?? 0) == (b?.Length ?? 0);
            for (var i = 0; i < 3; i++)
            {
                if (a.GetLength(i) != b.GetLength(i)) return false;
            }
            for (var i = 0; i < a.GetLength(0); i++)
            for (var j = 0; j < a.GetLength(1); j++)
            for (var k = 0; k < a.GetLength(2); k++)
            {
                if (!items.Inner.Same(a[i, j, k], b[i, j, k])) return false;
            }
            return true;
        }
    }
}
