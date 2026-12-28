// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Purr's language as C#, beside PurrNet.Cheetah.cs: queries, the World, results, tasks, parallel loops, commands and the
// attributes that say what code is. The lowering reads these declarations and runs none of their bodies: plain C# that
// calls one is told where the line belongs (PlainCSharp.Simulated).

using System;
using System.Collections;
using System.Collections.Generic;

namespace PurrNet.Cheetah
{
    // ---- What a method is ----

    [AttributeUsage(AttributeTargets.Method), JetBrains.Annotations.MeansImplicitUse] public sealed class CommandAttribute : Attribute { }

    // Only in development builds: the editor, and a player built with Development Build on. A release build has none of
    // its code, so a server can't be sent a [Dev, Command]. Code that isn't [Dev] can't use it.
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Class | AttributeTargets.Struct | AttributeTargets.Enum)] public sealed class DevAttribute : Attribute { }

    // The player a command came from: `[Sender] PlayerID sender`.
    [AttributeUsage(AttributeTargets.Parameter)] public sealed class SenderAttribute : Attribute { }

    // A handler's event as the server confirmed it, or a query row's binding from the confirmed world.
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Parameter | AttributeTargets.Field)] public sealed class VerifiedAttribute : Attribute { }

    // Runs when the named simulated field changes value: takes (), (T newValue), or (T oldValue, T newValue).
    // Combine with [Local] (and optionally [Verified]) to run on this machine instead of in the match.
    [AttributeUsage(AttributeTargets.Method), JetBrains.Annotations.MeansImplicitUse]
    public sealed class OnChangedAttribute : Attribute
    {
        public string Field { get; }
        public OnChangedAttribute(string field) => Field = field;
    }

    // A query row's binding as the tick started.
    [AttributeUsage(AttributeTargets.Field)] public sealed class PreviousAttribute : Attribute { }

    // Entities a view or handler runs for, by whether this machine's player owns them.
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Struct)] public sealed class WithOwnershipAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Struct)] public sealed class WithoutOwnershipAttribute : Attribute { }

    // ---- How a component is kept ----

    // A component kept in its entity's row beside a mark that says whether the entity has it: adding and removing it
    // moves no entity, and it makes no combination of its own with the other components an entity can have. Any other
    // component moves its entity to the rows of those that have the same ones, which code that asks for it then goes
    // straight to. For a component many entities gain and lose often, and for one of several that code gives to any
    // entity it is handed (each such doubles the combinations the game is compiled for).
    [AttributeUsage(AttributeTargets.Struct)] public sealed class SparseAttribute : Attribute { }

    // ---- Order ----
    // With none of these, two methods that touch the same things run in the order they are written: the scripts by
    // their path from the project's folder, then a script's methods from top to bottom (SimulateAttribute says how).

    /// <summary>
    /// Points in the tick for <see cref="BeforeAttribute"/> and <see cref="AfterAttribute"/>, like <c>[Simulate,
    /// After(Stages.Physics)]</c>.
    /// </summary>
    public enum Stages
    {
        /// <summary>
        /// Every normal <c>[Simulate]</c> method. <c>After(Stages.Tick)</c> replaces <c>LateUpdate</c>.
        /// </summary>
        Tick,
        /// <summary>The tick's 3D and 2D physics steps.</summary>
        Physics,
        /// <summary>
        /// The animators' step, before the physics. After it, bones are where this tick's animation has them, and a bone
        /// you move there stays moved for the tick.
        /// </summary>
        Animation,
    }

    /// <summary>The part of the tick this method runs in.</summary>
    [AttributeUsage(AttributeTargets.Method)]
    public sealed class StageAttribute : Attribute
    {
        public StageAttribute(object phase, int offset = 0) { }
    }

    // A declaration by `nameof(...)`, or a phase by its enum member.

    /// <summary>Runs this method before the named one, like <c>[Before(nameof(Move))]</c>.</summary>
    [AttributeUsage(AttributeTargets.Method, AllowMultiple = true)]
    public sealed class BeforeAttribute : Attribute
    {
        public BeforeAttribute(object what) { }
    }

    /// <summary>Runs this method after the named one, like <c>[After(nameof(Move))]</c>.</summary>
    [AttributeUsage(AttributeTargets.Method, AllowMultiple = true)]
    public sealed class AfterAttribute : Attribute
    {
        public AfterAttribute(object what) { }
    }

    // ---- Fields and declarations ----

    // An input's field in absolute terms, which a late player's guessed input keeps; one that guess lets go at once;
    // and a field views don't blend.
    [AttributeUsage(AttributeTargets.Field)] public sealed class AbsoluteAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Field)] public sealed class DontExtrapolateAttribute : Attribute { }

    /// <summary>
    /// An input's field that adds up what each <c>SetInput</c> gives it, until a tick takes it: <c>[Accumulate] public
    /// Vector2 recoil;</c> or <c>[Accumulate] public bool jump;</c>. The next tick has the whole sum, or true where any
    /// said so, and the tick after it has 0 or false again. So give <c>SetInput</c> what is new in this frame, and keep
    /// no sum of your own. A tick whose input is late has 0, and a later one has what it missed: each is in one tick.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)] public sealed class AccumulateAttribute : Attribute { }
    [Obsolete("[DontPredict] is now [DontExtrapolate]", true), System.ComponentModel.EditorBrowsable(System.ComponentModel.EditorBrowsableState.Never)]
    [AttributeUsage(AttributeTargets.Field)] public sealed class DontPredictAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Field)] public sealed class SnapAttribute : Attribute { }

    /// <summary>
    /// What the match came to, like <c>[MatchResult] static RaceResult result;</c>: a static of a struct of yours, one
    /// for the game. Set it or change it in any tick. A finished match's result is what it was when the match ended,
    /// and a replay of the match reads the same one back.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)] public sealed class MatchResultAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Parameter)]
    public sealed class ClampAttribute : Attribute
    {
        public ClampAttribute(float min, float max) { }
    }

    /// <summary>
    /// How fine a <see cref="TrackedTransform"/> is sent, in metres: <c>[Precision(0.001f)] public TrackedTransform leftFoot;</c>
    /// is to the millimetre. From 0.0001 (a tenth of a millimetre, which it is without this) to 0.1. Its rotation is
    /// coarser with it, down to about a third of a degree.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class PrecisionAttribute : Attribute
    {
        public PrecisionAttribute(float metres) { }
    }

    // UnityEngine has a MinAttribute too: Purr's is `using PurrNet.Cheetah.Builtins;`'s, with the other names both have
    namespace Builtins
    {
        [AttributeUsage(AttributeTargets.Field | AttributeTargets.Parameter)]
        public sealed class MinAttribute : Attribute
        {
            public MinAttribute(float min) { }
        }
    }

    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Parameter)]
    public sealed class MaxAttribute : Attribute
    {
        public MaxAttribute(float max) { }
    }

    [AttributeUsage(AttributeTargets.Field)] public sealed class RotationAttribute : Attribute { }

    // A fixed-size array field: `[Length(8)] public int[] lanes` is Purr's `int[8] lanes`.
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class LengthAttribute : Attribute
    {
        public LengthAttribute(int length) { }
    }

    // A command's ordering: its own channel, or none.
    [AttributeUsage(AttributeTargets.Method)]
    public sealed class ChannelAttribute : Attribute
    {
        public ChannelAttribute(object channel) { }
    }

    [AttributeUsage(AttributeTargets.Method)] public sealed class UnorderedAttribute : Attribute { }

    /// <summary>
    /// Keeps a [Command] on the server. No other player gets what it was called with, even one who sees its target.
    /// They get its results, of what they can see. In a game that hides nothing it changes nothing.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method)] public sealed class SecretAttribute : Attribute { }

    // An extern function's C name, when it differs: or DllImport's EntryPoint.
    [AttributeUsage(AttributeTargets.Method)]
    public sealed class NativeNameAttribute : Attribute
    {
        public NativeNameAttribute(string name) { }
    }

    // A model contract's field by its exact source name (`[Name("Right Hand")] public Bone hand;`), or an Animation
    // asset's clip in a file of several (`[Name("Root|Run")]`).
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class NameAttribute : Attribute
    {
        public NameAttribute(string name) { }
    }

    // `asset Grid2<Color> hero = "art/hero.png";` is `[Asset("art/hero.png")] public static readonly Grid2<Color> hero;`.
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class AssetAttribute : Attribute
    {
        public AssetAttribute(string path) { }
    }

    // ---- Queries ----

    // A query's row: its fields are the bindings, `entity` the row's handle; filters go on the struct.
    public interface IRow { }

    public struct Query<TRow> : IEnumerable<TRow> where TRow : struct, IRow
    {
        // `indexed foreach`: the loop promises to be indexed.
        public Query<TRow> Indexed() => this;

        // A row by ref, `foreach (ref var f in fighters)`: in local code, what the loop writes of a row's local
        // fields is written (Purr's `mut` binding)
        public Enumerator GetEnumerator() => throw PlainCSharp.Simulated("Query<TRow>");
        IEnumerator<TRow> IEnumerable<TRow>.GetEnumerator() => throw PlainCSharp.Simulated("Query<TRow>");
        IEnumerator IEnumerable.GetEnumerator() => throw PlainCSharp.Simulated("Query<TRow>");

        public struct Enumerator
        {
            readonly TRow[] row;

            Enumerator(TRow[] row) => this.row = row;

            public ref TRow Current => ref row[0];
            public bool MoveNext() => throw PlainCSharp.Simulated("Query<TRow>");
        }
    }

    // Something that jumps, for views: `entity.Snap()`, `board.Snap()` (a singleton), `f.since.Snap()` (one field).
    // Not named Snapping, which UnityEngine has: a script with both usings would find two
    public static class SnapOperations
    {
        public static void Snap(this Entity entity) => throw PlainCSharp.Simulated("Entity.Snap");
        public static void Snap<T>(this ref T value) where T : struct => throw PlainCSharp.Simulated("Snap");
    }

    // An input's bool against the previous tick, in match code: `input.jump.Down()` is Purr's `input.jump.down`.
    public static class InputEdges
    {
        public static bool Down(this bool held) => throw PlainCSharp.Simulated("bool.Down");
        public static bool Up(this bool held) => throw PlainCSharp.Simulated("bool.Up");
    }

    public static class EntityOperations
    {
        public static void Add<T>(this Entity entity, T component) where T : IComponent => throw PlainCSharp.Simulated("Entity.Add");
        public static void Remove<T>(this Entity entity) where T : IComponent => throw PlainCSharp.Simulated("Entity.Remove");
        public static void Add<T>(this LocalEntity entity, T component) where T : IComponent => throw PlainCSharp.Simulated("LocalEntity.Add");
        public static void Remove<T>(this LocalEntity entity) where T : IComponent => throw PlainCSharp.Simulated("LocalEntity.Remove");
    }

    // `local Spawn(...)`: this machine's own entities.
    public static class Local
    {
        public static LocalEntity Spawn<T1>(T1 a) where T1 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        public static LocalEntity Spawn<T1, T2>(T1 a, T2 b) where T1 : IComponent where T2 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        public static LocalEntity Spawn<T1, T2, T3>(T1 a, T2 b, T3 c)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        public static LocalEntity Spawn<T1, T2, T3, T4>(T1 a, T2 b, T3 c, T4 d)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        public static LocalEntity Spawn<T1, T2, T3, T4, T5>(T1 a, T2 b, T3 c, T4 d, T5 e)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        public static LocalEntity Spawn<T1, T2, T3, T4, T5, T6>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        public static LocalEntity Spawn<T1, T2, T3, T4, T5, T6, T7>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f, T7 g)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent where T7 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        public static LocalEntity Spawn<T1, T2, T3, T4, T5, T6, T7, T8>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f, T7 g, T8 h)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent where T7 : IComponent where T8 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
    }

    // ---- Parallel loops ----

    // A parallel loop step that mutates a row by ref (e.g. [Local] fields in a [View, Native] query)
    public delegate void RefAction<T>(ref T value);

    public static class Parallel
    {
        // `parallel (var f in fighters) { ... }`
        public static void ForEach<TRow>(Query<TRow> rows, Action<TRow> step) where TRow : struct, IRow => throw PlainCSharp.Simulated("Parallel.ForEach");
        public static void ForEach<TRow>(Query<TRow> rows, RefAction<TRow> step) where TRow : struct, IRow => throw PlainCSharp.Simulated("Parallel.ForEach");

        // `parallel (var i in items by 2 offset o) { ... }`: an element's index
        public static void For<T>(List<T> items, Action<int> step, int by = 1, int offset = 0) => throw PlainCSharp.Simulated("Parallel.For");
#if !GODOT

        // `parallel (var at in cells by int2(1, 2) offset int2(0, 1)) { ... }`: a cell's place
        public static void For<T>(Grid2<T> cells, Action<global::Unity.Mathematics.int2> step, global::Unity.Mathematics.int2 by = default, global::Unity.Mathematics.int2 offset = default) where T : struct => throw PlainCSharp.Simulated("Parallel.For");
        public static void For<T>(Grid3<T> cells, Action<global::Unity.Mathematics.int3> step, global::Unity.Mathematics.int3 by = default, global::Unity.Mathematics.int3 offset = default) where T : struct => throw PlainCSharp.Simulated("Parallel.For");
#endif
    }

    // Parallel loops as a foreach, whose body can change `ref` parameters as a lambda's can't
    public static class ParallelLoops
    {
        // `foreach (var f in fighters.Parallel())` or `foreach (ref var f in fighters.Parallel())` is `parallel (var f in fighters)`
        public static Query<TRow> Parallel<TRow>(this Query<TRow> rows) where TRow : struct, IRow => throw PlainCSharp.Simulated("Query<TRow>.Parallel");
        // `foreach (var i in items.Parallel(by: 2, offset: o))`: an element's index
        public static IEnumerable<int> Parallel<T>(this List<T> items, int by = 1, int offset = 0) => throw PlainCSharp.Simulated("List<T>.Parallel");
#if !GODOT
        // `foreach (var at in cells.Parallel(by: new int2(1, 2)))`: a cell's place
        public static IEnumerable<global::Unity.Mathematics.int2> Parallel<T>(this Grid2<T> cells, global::Unity.Mathematics.int2 by = default, global::Unity.Mathematics.int2 offset = default) where T : struct => throw PlainCSharp.Simulated("Grid2<T>.Parallel");
        public static IEnumerable<global::Unity.Mathematics.int3> Parallel<T>(this Grid3<T> cells, global::Unity.Mathematics.int3 by = default, global::Unity.Mathematics.int3 offset = default) where T : struct => throw PlainCSharp.Simulated("Grid3<T>.Parallel");
#endif
        // `indexed foreach` over a list
        public static List<T> Indexed<T>(this List<T> items) => items;
    }

#if !GODOT
    // ---- Meshes ----

    public partial struct Mesh<V>
    {
        // A mesh asset's vertices and triangles, to read on the CPU
        public List<V> vertices => throw PlainCSharp.Simulated("Mesh<V>.vertices");
        public List<int> indices => throw PlainCSharp.Simulated("Mesh<V>.indices");
    }

    // Purr's Color(float3 rgb, float a), which UnityEngine's Color has no constructor for: `Colors.Of(rgb, 1)`
    public static class Colors
    {
        public static UnityEngine.Color Of(global::Unity.Mathematics.float3 rgb, float a) => new UnityEngine.Color(rgb.x, rgb.y, rgb.z, a);
    }
#endif

    // ---- Commands: what the generated PurrCommands hands out ----

    // Where a command called from plain C# goes. Lowered code never runs this: Purr calls the command itself.
    // Unity's runtime sets `Sink` to submit to the running match, and Godot's bridge submits where no one set it.
    public static class Commands
    {
        public static Action<string, Entity?, object[]> Sink;

        public static void Submit(string command, Entity? entity, object[] values)
        {
#if GODOT
            if (Sink == null) PurrGodotBridge.SubmitCommand(command, entity, values);
#else
            if (Sink == null)
                throw new InvalidOperationException($"`{command}` was called with no match running");
#endif
            else Sink(command, entity, values);
        }
    }

    // ---- Results: `fails`, `try`, `??`, `is`, `!` ----

    public readonly struct Failure<E>
    {
        public readonly E error;
        public Failure(E error) => this.error = error;
    }

    public static class Results
    {
        // `fail e;` is `return Fail(e);`
        public static Failure<E> Fail<E>(E error) => new Failure<E>(error);
    }

    // A Result is what a function of the simulation gives, and what holds one there is the compiler's own: plain C# has
    // none to read, so making one and asking one both say so
    public readonly struct Result<T, E>
    {
        public static implicit operator Result<T, E>(T value) => throw PlainCSharp.Simulated("Result<T, E>");
        public static implicit operator Result<T, E>(Failure<E> failure) => throw PlainCSharp.Simulated("Result<T, E>");

        public T Try() => throw PlainCSharp.Simulated("Result<T, E>.Try");                      // try F()
        public T Or(T fallback) => throw PlainCSharp.Simulated("Result<T, E>.Or");              // F() ?? fallback
        public T OrDefault() => throw PlainCSharp.Simulated("Result<T, E>.OrDefault");          // F()!
        public bool TryGet(out T value) => throw PlainCSharp.Simulated("Result<T, E>.TryGet");  // F() is T value
        public bool Failed(out E error) => throw PlainCSharp.Simulated("Result<T, E>.Failed");  // F() is E error
        public bool Is(E error) => throw PlainCSharp.Simulated("Result<T, E>.Is");              // F() is E.Member
    }

    public readonly struct Result<E>
    {
        public static implicit operator Result<E>(Failure<E> failure) => throw PlainCSharp.Simulated("Result<E>");

        public static Result<E> Ok => throw PlainCSharp.Simulated("Result<E>.Ok");              // return; in a function that fails

        public void Try() => throw PlainCSharp.Simulated("Result<E>.Try");                      // try F();
        public void OrDefault() => throw PlainCSharp.Simulated("Result<E>.OrDefault");          // F()!;
        public bool Succeeded() => throw PlainCSharp.Simulated("Result<E>.Succeeded");
        public bool Failed(out E error) => throw PlainCSharp.Simulated("Result<E>.Failed");
        public bool Is(E error) => throw PlainCSharp.Simulated("Result<E>.Is");
    }

    // (Tasks, `async` and `await`: PurrTask.cs)
}
