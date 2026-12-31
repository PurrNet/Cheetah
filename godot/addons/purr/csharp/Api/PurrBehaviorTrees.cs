// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Deterministic behavior trees for simulated AI: lowers to packages/behaviortrees.
// Declare a static readonly BehaviorTree<T> on a SimulatedIdentity and call Tree.Run(this) in [Simulate].
// Example:
//   static readonly BehaviorTree<Guard> Brain = BehaviorTree<Guard>.Selector(
//       g => g.HandleStunned(), g => g.Chase(), g => g.Patrol());
// Note: Selector/Sequence resume a Running leaf directly on the next tick without re-checking earlier siblings;
// return BehaviorStatus.Success from per-tick priority leaves (or call Brain.Reset(this) on interrupts).
// The packages' page: behavior-trees.md.

using System;

namespace PurrNet.Cheetah
{
    /// <summary>What a step of a <see cref="BehaviorTree{T}"/> returns.</summary>
    public enum BehaviorStatus
    {
        /// <summary>Not done yet. The tree comes straight back to this step on the next tick.</summary>
        Running = 0,

        /// <summary>It worked.</summary>
        Success = 1,

        /// <summary>It didn't work, or doesn't apply now.</summary>
        Failure = 2
    }

    /// <summary>
    /// A step of a <see cref="BehaviorTree{T}"/>, like <c>g =&gt; g.Patrol()</c>, or steps put together with its static
    /// methods.
    /// </summary>
    public delegate BehaviorStatus BehaviorNode<T>(T agent);

    /// <summary>
    /// What an AI does each tick: try this, else that. Declare it once as a <c>static readonly</c> field of the class,
    /// and call <c>Run(this)</c> in a <c>[Simulate]</c> method. Each entity keeps its own place in the tree, as part of
    /// the match.
    /// </summary>
    public sealed class BehaviorTree<T>
    {
        internal BehaviorTree() { }

        /// <summary>Runs the children in order until one fails or is running. Succeeds if they all do.</summary>
        public static BehaviorNode<T> Sequence(params BehaviorNode<T>[] children) => default;

        /// <summary>
        /// Tries the children in order until one succeeds or is running. Fails if they all do. <para> It goes straight
        /// back to a running child on the next tick. Return <c>Success</c> from a step that something earlier in the
        /// list may interrupt. </para>
        /// </summary>
        public static BehaviorNode<T> Selector(params BehaviorNode<T>[] children) => default;

        /// <summary>Turns the child's success into failure, and its failure into success.</summary>
        public static BehaviorNode<T> Inverter(BehaviorNode<T> child) => default;

        /// <summary>Succeeds whether the child succeeds or fails.</summary>
        public static BehaviorNode<T> Succeeder(BehaviorNode<T> child) => default;

        /// <summary>
        /// Runs the child this many times, at most once a tick, and fails the first time the child does. 0 repeats
        /// forever.
        /// </summary>
        public static BehaviorNode<T> Repeat(int times, BehaviorNode<T> child) => default;

        /// <summary>Runs the child. Once it finishes, fails without running it again for this many ticks.</summary>
        public static BehaviorNode<T> Cooldown(int ticks, BehaviorNode<T> child) => default;

        /// <summary>Is running for this many ticks, then succeeds.</summary>
        public static BehaviorNode<T> Wait(int ticks) => default;

        /// <summary>A step that is a static method: <c>BehaviorTree&lt;Guard&gt;.Leaf(Patrol)</c>.</summary>
        public static BehaviorNode<T> Leaf(Func<T, BehaviorStatus> leaf) => default;

        public static implicit operator BehaviorTree<T>(BehaviorNode<T> root) => default;

        /// <summary>Runs the tree for this tick, from where the entity is in it. Simulated code only.</summary>
        public BehaviorStatus Run(T agent) => throw PlainCSharp.Simulated("BehaviorTree.Run");

        /// <summary>
        /// Starts the tree from the top for this entity, for example to interrupt a running step. Simulated code only.
        /// </summary>
        public void Reset(T agent) => throw PlainCSharp.Simulated("BehaviorTree.Reset");
    }
}
