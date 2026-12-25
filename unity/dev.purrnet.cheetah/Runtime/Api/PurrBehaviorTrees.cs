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
    public enum BehaviorStatus
    {
        Running = 0,
        Success = 1,
        Failure = 2
    }

    public delegate BehaviorStatus BehaviorNode<T>(T agent);

    public sealed class BehaviorTree<T>
    {
        internal BehaviorTree() { }

        public static BehaviorNode<T> Sequence(params BehaviorNode<T>[] children) => default;
        public static BehaviorNode<T> Selector(params BehaviorNode<T>[] children) => default;
        public static BehaviorNode<T> Inverter(BehaviorNode<T> child) => default;
        public static BehaviorNode<T> Succeeder(BehaviorNode<T> child) => default;
        public static BehaviorNode<T> Repeat(int times, BehaviorNode<T> child) => default;
        public static BehaviorNode<T> Cooldown(int ticks, BehaviorNode<T> child) => default;
        public static BehaviorNode<T> Wait(int ticks) => default;
        public static BehaviorNode<T> Leaf(Func<T, BehaviorStatus> leaf) => default;

        public static implicit operator BehaviorTree<T>(BehaviorNode<T> root) => default;

        public BehaviorStatus Run(T agent) => throw PlainCSharp.Simulated("BehaviorTree.Run");
        public void Reset(T agent) => throw PlainCSharp.Simulated("BehaviorTree.Reset");
    }
}
