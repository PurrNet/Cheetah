// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Generic attributes (C# 11: `-langversion:11` in csc.rsp, `preview` in Unity 6000.0 to 6000.4): event handlers (`[On<Events.Spawned>]`,
// `[On<Damage>]`), tick ordering (`[Before<Player>]`, `[After<Player>]`), and entity filters (`[With<Ball>]`,
// `[Without<Dead>]`).

using System;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Runs this method when <typeparamref name="T"/> happens. <para> Built-in events are in <see cref="Events"/>, like
    /// <see cref="Events.EarlySpawned"/> (Unity's <c>Awake</c>), <see cref="Events.Spawned"/> (<c>Start</c>) and <see
    /// cref="Events.Destroyed"/> (<c>OnDestroy</c>). Your own events are structs that implement <see cref="IEvent"/>:
    /// <c>[On&lt;Damage&gt;] void Hurt(Damage d)</c>. You can leave out the parameter if you don't read it. </para>
    /// <para> Methods for the same event run in script path order, then from top to bottom in each script. A handler
    /// can wait if it returns <c>IEnumerator</c> or <c>async PurrTask</c>. </para>
    /// </summary>
    [AttributeUsage(AttributeTargets.Method), JetBrains.Annotations.MeansImplicitUse]
    public sealed class OnAttribute<T> : Attribute where T : struct, IEvent { }

    /// <summary>Runs this method before the <c>[Simulate]</c> methods of <typeparamref name="T"/>.</summary>
    [AttributeUsage(AttributeTargets.Method, AllowMultiple = true)]
#if GODOT
    public sealed class BeforeAttribute<T> : Attribute where T : class, ISimulatedNode { }
#else
    public sealed class BeforeAttribute<T> : Attribute where T : SimulatedIdentity { }
#endif

    /// <summary>Runs this method after the <c>[Simulate]</c> methods of <typeparamref name="T"/>.</summary>
    [AttributeUsage(AttributeTargets.Method, AllowMultiple = true)]
#if GODOT
    public sealed class AfterAttribute<T> : Attribute where T : class, ISimulatedNode { }
#else
    public sealed class AfterAttribute<T> : Attribute where T : SimulatedIdentity { }
#endif

    /// <summary>Only entities that have <typeparamref name="T"/>, like <c>[With&lt;Owner&gt;]</c> for those a player owns.</summary>
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Struct | AttributeTargets.Parameter, AllowMultiple = true)]
    public sealed class WithAttribute<T> : Attribute
    {
        /// <summary>Looks for a component of this machine's own: <c>[With&lt;Sun&gt;(Local = true)]</c>.</summary>
        public bool Local;
    }

    /// <summary>Only entities that don't have <typeparamref name="T"/>.</summary>
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Struct | AttributeTargets.Parameter, AllowMultiple = true)]
    public sealed class WithoutAttribute<T> : Attribute
    {
        /// <summary>Looks for a component of this machine's own: <c>[With&lt;Sun&gt;(Local = true)]</c>.</summary>
        public bool Local;
    }
}
