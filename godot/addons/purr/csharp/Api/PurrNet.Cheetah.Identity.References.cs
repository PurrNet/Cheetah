// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// What a reference to another entity has, and an Entity. In plain C# the questions are answered as the frame shows the
// match: Unity's post-processor rewrites them to its own (Editor/CodeGen/IdentityWeaver.cs), so its bodies are reached only
// through a method's own type parameter, and Godot's bridge answers here.

namespace PurrNet.Cheetah
{
    // A reference to another entity, by one of its identities (a field `public Health target;`, a local, a row of
    // FindAll), and an `Entity` as what a GameObject is to Unity: the lowering reads these as it reads Unity's own
    // GetComponent<T>() on a reference.
    public static partial class Identities
    {
        /// <summary>
        /// This reference as it was at the start of the tick. Reading it doesn't wait for other methods of the tick.
        /// </summary>
#if GODOT
        public static T Previous<T>(this T identity) where T : class, ISimulatedNode => throw PlainCSharp.Simulated("SimulatedIdentity.Previous");
#else
        public static T Previous<T>(this T identity) where T : SimulatedIdentity => throw PlainCSharp.Simulated("SimulatedIdentity.Previous");
#endif

        /// <summary>
        /// A reference to the entity's component: <c>hit.attacker.GetComponent&lt;Health&gt;().value -= 1</c>.
        /// </summary>
#if GODOT
        public static T GetComponent<T>(this Entity entity) where T : IComponent => PurrGodotBridge.TryGet<T>(entity, out var component) ? component : default;
#else
        public static T GetComponent<T>(this Entity entity) where T : IComponent => throw PlainCSharp.Simulated("Entity.GetComponent");
#endif

        /// <summary>
        /// Whether the entity has the component, with a reference to it in <paramref name="component"/>.
        /// </summary>
#if GODOT
        public static bool TryGetComponent<T>(this Entity entity, out T component) where T : IComponent => PurrGodotBridge.TryGet(entity, out component);
#else
        public static bool TryGetComponent<T>(this Entity entity, out T component) where T : IComponent => throw PlainCSharp.Simulated("Entity.TryGetComponent");
#endif

        /// <summary>Whether the entity has the component.</summary>
#if GODOT
        public static bool HasComponent<T>(this Entity entity) where T : IComponent => PurrGodotBridge.Has<T>(entity);
#else
        public static bool HasComponent<T>(this Entity entity) where T : IComponent => throw PlainCSharp.Simulated("Entity.HasComponent");
#endif
    }
}
