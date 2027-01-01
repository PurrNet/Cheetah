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

    /// <summary>
    /// Something a player asks of the match, like buying an item. Calling the method sends it to the server, and it
    /// runs in the match on every machine. <para> Say who may send it: add <c>[WithOwnership]</c> for the object's
    /// owner only, or take <c>[Sender] PlayerID sender</c> and check it. </para> <para> <c>[Dev, Command]</c> also
    /// lists it in the console. <c>[Dev, Command, Local]</c> is a console command that runs only on this machine.
    /// </para>
    /// </summary>
    [AttributeUsage(AttributeTargets.Method), JetBrains.Annotations.MeansImplicitUse] public sealed class CommandAttribute : Attribute { }

    /// <summary>
    /// Says whether this player's machine predicts the object: <c>[ShouldPredict] bool ChasesMe(PlayerID player) => target
    /// == player;</c>. <para> It is given the player this machine plays. Return true to predict the object, or false to
    /// show what the server confirmed. It replaces the prediction settings for that object. It can read the match and
    /// <c>PlayerCamera.Of(player)</c>, and can't change anything. </para> <para> A static one takes the simulated
    /// classes an object must have. With more than one on an object, one that returns true is enough. </para>
    /// </summary>
    [AttributeUsage(AttributeTargets.Method), JetBrains.Annotations.MeansImplicitUse] public sealed class ShouldPredictAttribute : Attribute { }

    /// <summary>
    /// Only in development builds: the editor, and a player built with development on. Release builds have none of its
    /// code, so nobody can send them a <c>[Dev, Command]</c>. Code that isn't <c>[Dev]</c> can't use it.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Class | AttributeTargets.Struct | AttributeTargets.Enum)] public sealed class DevAttribute : Attribute { }

    /// <summary>
    /// On a <c>[Command]</c>'s parameter: the player who sent it, like <c>[Sender] PlayerID sender</c>. The server
    /// fills it in, so it can't be faked.
    /// </summary>
    [AttributeUsage(AttributeTargets.Parameter)] public sealed class SenderAttribute : Attribute { }

    /// <summary>
    /// Waits for what the server confirmed, instead of what this machine predicts. On an <c>[On&lt;T&gt;, Local]</c>,
    /// <c>[OnChanged, Local]</c> or <c>[ViewCall]</c> method, it runs once the server confirms the tick, so never for a
    /// wrong prediction. On a component or singleton a view or a query row reads, it gives the last confirmed value.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Parameter | AttributeTargets.Field)] public sealed class VerifiedAttribute : Attribute { }

    /// <summary>
    /// Runs this method when the named field changes: <c>[OnChanged(nameof(health))] void Hurt(int before, int
    /// now)</c>. It can take nothing, the new value, or the old and the new one. Add <c>[Local]</c> to run it on this
    /// machine instead of in the match, for a sound or a health bar, and <c>[Verified]</c> to wait until the server
    /// confirms the change.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method), JetBrains.Annotations.MeansImplicitUse]
    public sealed class OnChangedAttribute : Attribute
    {
        /// <summary>The name of the field.</summary>
        public string Field { get; }
        /// <inheritdoc cref="OnChangedAttribute"/>
        public OnChangedAttribute(string field) => Field = field;
    }

    /// <summary>
    /// On a query row's field: the component as it was when the tick started, before any change made in this tick.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)] public sealed class PreviousAttribute : Attribute { }

    /// <summary>
    /// On a <c>[Command]</c>: only the player who owns the object can send it. On a <c>[View]</c> or an
    /// <c>[On&lt;T&gt;, Local]</c> method: runs only for objects this machine's player owns.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Struct)] public sealed class WithOwnershipAttribute : Attribute { }

    /// <summary>
    /// On a <c>[Command]</c>: only players who don't own the object can send it. On a <c>[View]</c> or an
    /// <c>[On&lt;T&gt;, Local]</c> method: runs only for objects this machine's player doesn't own.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Struct)] public sealed class WithoutOwnershipAttribute : Attribute { }

    // ---- How a component is kept ----

    /// <summary>
    /// Makes this component cheap to add and remove, for one that many entities gain and lose often, like a short stun.
    /// Code that looks for it is a little slower, as it has to check more entities.
    /// </summary>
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
        /// <inheritdoc cref="StageAttribute"/>
        public StageAttribute(object phase, int offset = 0) { }
    }

    // A declaration by `nameof(...)`, or a phase by its enum member.

    /// <summary>Runs this method before the named one, like <c>[Before(nameof(Move))]</c>.</summary>
    [AttributeUsage(AttributeTargets.Method, AllowMultiple = true)]
    public sealed class BeforeAttribute : Attribute
    {
        /// <inheritdoc cref="BeforeAttribute"/>
        public BeforeAttribute(object what) { }
    }

    /// <summary>Runs this method after the named one, like <c>[After(nameof(Move))]</c>.</summary>
    [AttributeUsage(AttributeTargets.Method, AllowMultiple = true)]
    public sealed class AfterAttribute : Attribute
    {
        /// <inheritdoc cref="AfterAttribute"/>
        public AfterAttribute(object what) { }
    }

    // ---- Fields and declarations ----

    /// <summary>
    /// On an input's field: keeps its last value for as long as another player's input is late. Use it for where
    /// something is or which one is picked, like an aim or a chosen weapon. Without it, the field goes back to its
    /// default after a moment, as if the player let go.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)] public sealed class AbsoluteAttribute : Attribute { }

    /// <summary>
    /// On an input's field: goes back to its default as soon as another player's input is late, so a jump isn't held
    /// down for them.
    /// </summary>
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

    /// <summary>
    /// Views see this field as the latest tick has it, instead of blended between the last two. Use it for values that
    /// jump, like a timer that resets or an angle that wraps.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)] public sealed class SnapAttribute : Attribute { }

    /// <summary>
    /// What the match came to, like <c>[MatchResult] static RaceResult result;</c>: a static of a struct of yours, one
    /// for the game. Set it or change it in any tick. A finished match's result is what it was when the match ended,
    /// and a replay of the match reads the same one back.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)] public sealed class MatchResultAttribute : Attribute { }

    /// <summary>
    /// Keeps an input's field or a <c>[Command]</c>'s parameter from <c>min</c> to <c>max</c>: <c>[Clamp(-1, 1)] public
    /// Vector2 move;</c> limits each axis. Every machine applies it before your code reads the value, so a changed
    /// client can't send more.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Parameter)]
    public sealed class ClampAttribute : Attribute
    {
        /// <inheritdoc cref="ClampAttribute"/>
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
        /// <inheritdoc cref="PrecisionAttribute"/>
        public PrecisionAttribute(float metres) { }
    }

    // UnityEngine has a MinAttribute too: Purr's is `using PurrNet.Cheetah.Builtins;`'s, with the other names both have
    namespace Builtins
    {
        /// <summary>
        /// Keeps an input's field or a <c>[Command]</c>'s parameter at <c>min</c> or more. Every machine applies it
        /// before your code reads the value, so a changed client can't send less.
        /// </summary>
        [AttributeUsage(AttributeTargets.Field | AttributeTargets.Parameter)]
        public sealed class MinAttribute : Attribute
        {
            /// <inheritdoc cref="MinAttribute"/>
            public MinAttribute(float min) { }
        }
    }

    /// <summary>
    /// Keeps an input's field or a <c>[Command]</c>'s parameter at <c>max</c> or less. Every machine applies it before
    /// your code reads the value, so a changed client can't send more.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Parameter)]
    public sealed class MaxAttribute : Attribute
    {
        /// <inheritdoc cref="MaxAttribute"/>
        public MaxAttribute(float max) { }
    }

    /// <summary>
    /// A rotation: a quaternion, or an angle in radians. Views turn it smoothly the short way between ticks, and ease
    /// it to its right place after a wrong prediction. Simulated code reads the exact value.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)] public sealed class RotationAttribute : Attribute { }

    /// <summary>
    /// Gives an array field a fixed size: <c>[Length(8)] public int[] lanes;</c> always has 8 elements.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class LengthAttribute : Attribute
    {
        /// <inheritdoc cref="LengthAttribute"/>
        public LengthAttribute(int length) { }
    }

    /// <summary>
    /// Sends this <c>[Command]</c> in a channel of its own, named by an enum's member:
    /// <c>[Channel(Channels.Uploads)]</c>. A player's commands run in the order they were sent within a channel, but
    /// not across channels, so a chat message never waits for an upload.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method)]
    public sealed class ChannelAttribute : Attribute
    {
        /// <inheritdoc cref="ChannelAttribute"/>
        public ChannelAttribute(object channel) { }
    }

    /// <summary>
    /// This <c>[Command]</c> has no order: it runs once, in whichever tick it arrives, before or after commands sent
    /// earlier.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method)] public sealed class UnorderedAttribute : Attribute { }

    /// <summary>
    /// Keeps a [Command] on the server. No other player gets what it was called with, even one who sees its target.
    /// They get its results, of what they can see. In a game that hides nothing it changes nothing.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method)] public sealed class SecretAttribute : Attribute { }

    /// <summary>
    /// The name of the C function an <c>extern</c> method calls, where it isn't the method's own name.
    /// <c>DllImport</c>'s <c>EntryPoint</c> does the same.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method)]
    public sealed class NativeNameAttribute : Attribute
    {
        /// <inheritdoc cref="NativeNameAttribute"/>
        public NativeNameAttribute(string name) { }
    }

    /// <summary>
    /// The exact name in the model file, where the field's name differs: <c>[Name("Right Hand")] public Bone hand;</c>.
    /// On an <c>Animation</c> asset, picks one clip of a file that has several: <c>[Name("Root|Run")]</c>.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class NameAttribute : Attribute
    {
        /// <inheritdoc cref="NameAttribute"/>
        public NameAttribute(string name) { }
    }

    /// <summary>
    /// Loads a file of the game as a static field: <c>[Asset("art/hero.png")] public static readonly Grid2&lt;Color&gt;
    /// hero;</c>.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class AssetAttribute : Attribute
    {
        /// <inheritdoc cref="AssetAttribute"/>
        public AssetAttribute(string path) { }
    }

    // ---- Queries ----

    /// <summary>
    /// Marks a struct as a query's row. Each field is a component to read, and <c>entity</c> is the row's entity.
    /// Filters like <c>[With&lt;T&gt;]</c> go on the struct.
    /// </summary>
    public interface IRow { }

    /// <summary>
    /// Every entity that has a row's components: loop over it with <c>foreach</c>. Take one as a method's parameter:
    /// <c>[Simulate] static void Fight(Query&lt;Fighter&gt; fighters)</c>.
    /// </summary>
    public struct Query<TRow> : IEnumerable<TRow> where TRow : struct, IRow
    {
        /// <summary>
        /// Requires the loop to use an index: <c>foreach (var f in fighters.Indexed())</c> is an error where it can't.
        /// </summary>
        public Query<TRow> Indexed() => this;

        /// <summary>
        /// Loops over the rows. With <c>foreach (ref var f in fighters)</c>, local code can also change a row's
        /// <c>[Local]</c> fields.
        /// </summary>
        public Enumerator GetEnumerator() => throw PlainCSharp.Simulated("Query<TRow>");
        IEnumerator<TRow> IEnumerable<TRow>.GetEnumerator() => throw PlainCSharp.Simulated("Query<TRow>");
        IEnumerator IEnumerable.GetEnumerator() => throw PlainCSharp.Simulated("Query<TRow>");

        /// <summary>What a <c>foreach</c> over the query uses.</summary>
        public struct Enumerator
        {
            readonly TRow[] row;

            Enumerator(TRow[] row) => this.row = row;

            /// <summary>The current row.</summary>
            public ref TRow Current => ref row[0];

            /// <summary>Goes to the next row. False after the last one.</summary>
            public bool MoveNext() => throw PlainCSharp.Simulated("Query<TRow>");
        }
    }

    // Something that jumps, for views: `entity.Snap()`, `board.Snap()` (a singleton), `f.since.Snap()` (one field).
    // Not named Snapping, which UnityEngine has: a script with both usings would find two
    /// <summary>Shows a jump, like a teleport or a camera cut, right away instead of blending to it.</summary>
    public static class SnapOperations
    {
        /// <summary>
        /// Views show the entity's new values right away instead of blending from the old ones: call it after a
        /// teleport.
        /// </summary>
        public static void Snap(this Entity entity) => throw PlainCSharp.Simulated("Entity.Snap");

        /// <summary>
        /// Views show this new value right away instead of blending from the old one. Works on a singleton or one
        /// field: <c>door.angle.Snap()</c>.
        /// </summary>
        public static void Snap<T>(this ref T value) where T : struct => throw PlainCSharp.Simulated("Snap");
    }

    /// <summary>Tells when a bool of an input changed.</summary>
    public static class InputEdges
    {
        /// <summary>
        /// Whether this input was pressed this tick: true now and false in the previous tick. Simulated code only.
        /// </summary>
        public static bool Down(this bool held) => throw PlainCSharp.Simulated("bool.Down");

        /// <summary>
        /// Whether this input was released this tick: false now and true in the previous tick. Simulated code only.
        /// </summary>
        public static bool Up(this bool held) => throw PlainCSharp.Simulated("bool.Up");
    }

    /// <summary>Adds components to entities and removes them.</summary>
    public static class EntityOperations
    {
        /// <summary>
        /// Adds a component to the entity. The code that adds it can use it right away, and the rest of the match has
        /// it from the end of the tick. Simulated code only.
        /// </summary>
        public static void Add<T>(this Entity entity, T component) where T : IComponent => throw PlainCSharp.Simulated("Entity.Add");

        /// <summary>Removes a component from the entity at the end of the tick. Simulated code only.</summary>
        public static void Remove<T>(this Entity entity) where T : IComponent => throw PlainCSharp.Simulated("Entity.Remove");

        /// <summary>Adds a component to an entity of this machine's own. Local code only.</summary>
        public static void Add<T>(this LocalEntity entity, T component) where T : IComponent => throw PlainCSharp.Simulated("LocalEntity.Add");

        /// <summary>Removes a component from an entity of this machine's own. Local code only.</summary>
        public static void Remove<T>(this LocalEntity entity) where T : IComponent => throw PlainCSharp.Simulated("LocalEntity.Remove");
    }

    /// <summary>
    /// Spawns entities that exist only on this machine, like particles. They are never sent, and the match can't see
    /// them.
    /// </summary>
    public static class Local
    {
        /// <summary>Spawns an entity with these components on this machine only. Local code only.</summary>
        public static LocalEntity Spawn<T1>(T1 a) where T1 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static LocalEntity Spawn<T1, T2>(T1 a, T2 b) where T1 : IComponent where T2 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static LocalEntity Spawn<T1, T2, T3>(T1 a, T2 b, T3 c)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static LocalEntity Spawn<T1, T2, T3, T4>(T1 a, T2 b, T3 c, T4 d)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static LocalEntity Spawn<T1, T2, T3, T4, T5>(T1 a, T2 b, T3 c, T4 d, T5 e)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static LocalEntity Spawn<T1, T2, T3, T4, T5, T6>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static LocalEntity Spawn<T1, T2, T3, T4, T5, T6, T7>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f, T7 g)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent where T7 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static LocalEntity Spawn<T1, T2, T3, T4, T5, T6, T7, T8>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f, T7 g, T8 h)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent where T7 : IComponent where T8 : IComponent => throw PlainCSharp.Simulated("Local.Spawn");
    }

    // ---- Parallel loops ----

    /// <summary>
    /// A step of a parallel loop that can change its row, like its <c>[Local]</c> fields in a <c>[View, Native]</c>
    /// method.
    /// </summary>
    public delegate void RefAction<T>(ref T value);

    /// <summary>Loops that run on several threads.</summary>
    public static class Parallel
    {
        /// <summary>
        /// Runs <paramref name="step"/> for each row, on several threads. It's an error if a step changes something
        /// another one could use.
        /// </summary>
        public static void ForEach<TRow>(Query<TRow> rows, Action<TRow> step) where TRow : struct, IRow => throw PlainCSharp.Simulated("Parallel.ForEach");
        /// <inheritdoc cref="ForEach{TRow}(Query{TRow}, Action{TRow})"/>
        public static void ForEach<TRow>(Query<TRow> rows, RefAction<TRow> step) where TRow : struct, IRow => throw PlainCSharp.Simulated("Parallel.ForEach");

        /// <summary>
        /// Runs <paramref name="step"/> for each index of the list, on several threads. <c>by</c> skips ahead that many
        /// each time, starting at <c>offset</c>.
        /// </summary>
        public static void For<T>(List<T> items, Action<int> step, int by = 1, int offset = 0) => throw PlainCSharp.Simulated("Parallel.For");
#if !GODOT

        /// <summary>
        /// Runs <paramref name="step"/> for each cell's place in the grid, on several threads. <c>by</c> skips ahead
        /// that many on each axis, starting at <c>offset</c>.
        /// </summary>
        public static void For<T>(Grid2<T> cells, Action<global::Unity.Mathematics.int2> step, global::Unity.Mathematics.int2 by = default, global::Unity.Mathematics.int2 offset = default) where T : struct => throw PlainCSharp.Simulated("Parallel.For");

        /// <summary>
        /// Runs <paramref name="step"/> for each cell's place in the grid, on several threads. <c>by</c> skips ahead
        /// that many on each axis, starting at <c>offset</c>.
        /// </summary>
        public static void For<T>(Grid3<T> cells, Action<global::Unity.Mathematics.int3> step, global::Unity.Mathematics.int3 by = default, global::Unity.Mathematics.int3 offset = default) where T : struct => throw PlainCSharp.Simulated("Parallel.For");
#endif
    }

    /// <summary>Runs a <c>foreach</c> on several threads: add <c>.Parallel()</c> to what it loops over.</summary>
    public static class ParallelLoops
    {
        /// <summary>
        /// Runs the <c>foreach</c> over these rows on several threads: <c>foreach (var f in fighters.Parallel())</c>.
        /// It's an error if a row's code changes something another row's could use.
        /// </summary>
        public static Query<TRow> Parallel<TRow>(this Query<TRow> rows) where TRow : struct, IRow => throw PlainCSharp.Simulated("Query<TRow>.Parallel");

        /// <summary>
        /// Loops over the list's indices on several threads: <c>foreach (var i in items.Parallel(by: 2))</c>. <c>by</c>
        /// skips ahead that many each time, starting at <c>offset</c>.
        /// </summary>
        public static IEnumerable<int> Parallel<T>(this List<T> items, int by = 1, int offset = 0) => throw PlainCSharp.Simulated("List<T>.Parallel");
#if !GODOT
        /// <summary>
        /// Loops over the places of the grid's cells on several threads. <c>by</c> skips ahead that many on each axis,
        /// starting at <c>offset</c>.
        /// </summary>
        public static IEnumerable<global::Unity.Mathematics.int2> Parallel<T>(this Grid2<T> cells, global::Unity.Mathematics.int2 by = default, global::Unity.Mathematics.int2 offset = default) where T : struct => throw PlainCSharp.Simulated("Grid2<T>.Parallel");

        /// <summary>
        /// Loops over the places of the grid's cells on several threads. <c>by</c> skips ahead that many on each axis,
        /// starting at <c>offset</c>.
        /// </summary>
        public static IEnumerable<global::Unity.Mathematics.int3> Parallel<T>(this Grid3<T> cells, global::Unity.Mathematics.int3 by = default, global::Unity.Mathematics.int3 offset = default) where T : struct => throw PlainCSharp.Simulated("Grid3<T>.Parallel");
#endif
        /// <summary>
        /// Requires the loop to use an index: <c>foreach (var item in items.Indexed())</c> is an error where it can't.
        /// </summary>
        public static List<T> Indexed<T>(this List<T> items) => items;
    }

#if !GODOT
    // ---- Meshes ----

    public partial struct Mesh<V>
    {
        /// <summary>The mesh asset's vertices.</summary>
        public List<V> vertices => throw PlainCSharp.Simulated("Mesh<V>.vertices");

        /// <summary>The mesh asset's triangles, as three indices into <c>vertices</c> each.</summary>
        public List<int> indices => throw PlainCSharp.Simulated("Mesh<V>.indices");
    }

    /// <summary>Makes colors from Unity.Mathematics' vectors.</summary>
    public static class Colors
    {
        /// <summary>A color from its red, green and blue, and its alpha.</summary>
        public static UnityEngine.Color Of(global::Unity.Mathematics.float3 rgb, float a) => new UnityEngine.Color(rgb.x, rgb.y, rgb.z, a);
    }
#endif

    // ---- Commands: what the generated PurrCommands hands out ----

    // Where a command called from plain C# goes. Lowered code never runs this: Purr calls the command itself.
    // Unity's runtime sets `Sink` to submit to the running match, and Godot's bridge submits where no one set it.
    /// <summary>Sends commands from plain C#. The generated <c>PurrCommands</c> calls it.</summary>
    public static class Commands
    {
        /// <summary>Where commands go. The running game sets it.</summary>
        public static Action<string, Entity?, object[]> Sink;

        /// <summary>Sends the command with this name to an entity, or to the match with none.</summary>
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

    /// <summary>What <c>Results.Fail</c> returns: the error of a method that failed.</summary>
    public readonly struct Failure<E>
    {
        /// <summary>Why it failed.</summary>
        public readonly E error;

        /// <summary>A failure with this error.</summary>
        public Failure(E error) => this.error = error;
    }

    /// <summary>Makes the failures a method that returns a <c>Result</c> gives back.</summary>
    public static class Results
    {
        /// <summary>
        /// Returns a failure from a method that returns a <c>Result</c>: <c>return Fail(BuyError.TooExpensive);</c>.
        /// </summary>
        public static Failure<E> Fail<E>(E error) => new Failure<E>(error);
    }

    /// <summary>
    /// What a method of the simulation returns when it can fail: a value, or an error that says why. Return the value
    /// itself, or <c>Fail(error)</c>. Simulated code only.
    /// </summary>
    public readonly struct Result<T, E>
    {
        public static implicit operator Result<T, E>(T value) => throw PlainCSharp.Simulated("Result<T, E>");
        public static implicit operator Result<T, E>(Failure<E> failure) => throw PlainCSharp.Simulated("Result<T, E>");

        /// <summary>The value. If it failed, this method returns the same error to its own caller.</summary>
        public T Try() => throw PlainCSharp.Simulated("Result<T, E>.Try");                      // try F()

        /// <summary>The value, or <paramref name="fallback"/> if it failed.</summary>
        public T Or(T fallback) => throw PlainCSharp.Simulated("Result<T, E>.Or");              // F() ?? fallback

        /// <summary>The value, or its type's default if it failed.</summary>
        public T OrDefault() => throw PlainCSharp.Simulated("Result<T, E>.OrDefault");          // F()!

        /// <summary>Whether it worked, with the value in <paramref name="value"/>.</summary>
        public bool TryGet(out T value) => throw PlainCSharp.Simulated("Result<T, E>.TryGet");  // F() is T value

        /// <summary>Whether it failed, with why in <paramref name="error"/>.</summary>
        public bool Failed(out E error) => throw PlainCSharp.Simulated("Result<T, E>.Failed");  // F() is E error

        /// <summary>Whether it failed with this error.</summary>
        public bool Is(E error) => throw PlainCSharp.Simulated("Result<T, E>.Is");              // F() is E.Member
    }

    /// <summary>
    /// What a method of the simulation returns when it can fail but has no value: <c>Result&lt;E&gt;.Ok</c>, or
    /// <c>Fail(error)</c>. Simulated code only.
    /// </summary>
    public readonly struct Result<E>
    {
        public static implicit operator Result<E>(Failure<E> failure) => throw PlainCSharp.Simulated("Result<E>");

        /// <summary>It worked.</summary>
        public static Result<E> Ok => throw PlainCSharp.Simulated("Result<E>.Ok");              // return; in a function that fails

        /// <summary>Goes on if it worked. If it failed, this method returns the same error to its own caller.</summary>
        public void Try() => throw PlainCSharp.Simulated("Result<E>.Try");                      // try F();

        /// <summary>Goes on whether it worked or not.</summary>
        public void OrDefault() => throw PlainCSharp.Simulated("Result<E>.OrDefault");          // F()!;

        /// <summary>Whether it worked.</summary>
        public bool Succeeded() => throw PlainCSharp.Simulated("Result<E>.Succeeded");

        /// <summary>Whether it failed, with why in <paramref name="error"/>.</summary>
        public bool Failed(out E error) => throw PlainCSharp.Simulated("Result<E>.Failed");

        /// <summary>Whether it failed with this error.</summary>
        public bool Is(E error) => throw PlainCSharp.Simulated("Result<E>.Is");
    }

    // (Tasks, `async` and `await`: PurrTask.cs)
}
