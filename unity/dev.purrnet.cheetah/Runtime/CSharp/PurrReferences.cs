// A reference to another object inside a struct of the game's own (`public struct Hit : IEvent { public Enemy by; }`):
// the match keeps the entity, and plain C# that is handed the struct (an [On<T>, Local]'s event, a singleton's value, a
// component read by its Entity) is handed the object showing it, as a simulated class's own field of that type is
// (IdentityWeave.Refer, ReferThrough and ReferBody): a simulated class, an interface of them, a PurrRigidbody,
// PurrRigidbody2D, PurrWheelCollider, PurrAnimator or character controller, a Transform, a GameObject or a collider. Null
// where no object shows the entity.
// PurrLayout asks for what reads each as it plans the struct, once a type and a running game.

using System;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;
using UnityEngine.Scripting;

namespace PurrNet.Cheetah.Unity
{
    internal static class PurrReferences
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            PurrCodecs.Reference = Codec;
            PurrCodecs.Row = Row;
        }

        // What reads a field of the C# type `type` that the match keeps as the number of the asset the build baked, null
        // for no ScriptableObject
        internal static object Row(Type type, int size) =>
            typeof(ScriptableObject).IsAssignableFrom(type) ? Activator.CreateInstance(typeof(PurrRowCodec<>).MakeGenericType(type), size) : null;

        // What reads a field of the C# type `type` that the match keeps as an entity, null for no type that names one
        internal static object Codec(Type type)
        {
            var codec = typeof(SimulatedIdentity).IsAssignableFrom(type) ? typeof(PurrIdentityCodec<>)
                : type.IsInterface ? typeof(PurrThroughCodec<>)
                : type == typeof(GameObject) ? typeof(PurrGameObjectCodec)
                : typeof(Component).IsAssignableFrom(type) ? typeof(PurrComponentCodec<>)
                : null;
            if (codec == null) return null;
            return Activator.CreateInstance(codec.IsGenericTypeDefinition ? codec.MakeGenericType(type) : codec);
        }
    }

    // A reference's 16 bytes, an entity's handle, as the object `T` names
    internal abstract unsafe class PurrReferenceCodec<T> : PurrCodec<T> where T : class
    {
        protected PurrReferenceCodec()
        {
            Size = 16;
        }

        protected abstract T Found(IntPtr at, T had);
        protected abstract void Name(IntPtr at, T named);

        internal override T Read(byte* at, PurrPacket packet, PurrRunner runner, T had) => at != null ? Found((IntPtr)at, had) : null;

        internal override void Write(in T value, byte* at, PurrLocalWriter writer, int offset) => Name((IntPtr)at, value);

        internal override bool Same(in T a, in T b) => ReferenceEquals(a, b);
    }

    internal sealed class PurrIdentityCodec<T> : PurrReferenceCodec<T> where T : SimulatedIdentity
    {
        [Preserve]
        public PurrIdentityCodec()
        {
        }

        protected override T Found(IntPtr at, T had) => IdentityWeave.Refer(at, 0, had);
        protected override void Name(IntPtr at, T named) => IdentityWeave.Name(at, 0, named);
    }

    internal sealed class PurrThroughCodec<T> : PurrReferenceCodec<T> where T : class
    {
        [Preserve]
        public PurrThroughCodec()
        {
        }

        protected override T Found(IntPtr at, T had) => IdentityWeave.ReferThrough(at, 0, had);
        protected override void Name(IntPtr at, T named) => IdentityWeave.Name(at, 0, named as SimulatedIdentity);
    }

    internal sealed class PurrComponentCodec<T> : PurrReferenceCodec<T> where T : Component
    {
        // Each with its Unity module, but the agent, which needs none: a project may have none of them
        static readonly bool body = typeof(T) == typeof(PurrNavMeshAgent)
#if PURR_UNITY_AI
            || typeof(T) == typeof(UnityEngine.AI.NavMeshObstacle)
#pragma warning disable 618 // Unity's older link, which scenes still have
            || typeof(T) == typeof(UnityEngine.AI.OffMeshLink)
#pragma warning restore 618
#endif
#if PURR_AI_NAVIGATION
            || typeof(T) == typeof(global::Unity.AI.Navigation.NavMeshLink)
#endif
#if PURR_UNITY_TILEMAP
            || typeof(T) == typeof(UnityEngine.Tilemaps.Tilemap)
            || typeof(T) == typeof(Grid)
#endif
#if PURR_UNITY_ANIMATION
            || typeof(T) == typeof(PurrAnimator)
#endif
#if PURR_UNITY_PHYSICS
            || typeof(T) == typeof(PurrRigidbody)
            || typeof(T) == typeof(PurrCharacterController)
            || typeof(T) == typeof(CharacterController)
#endif
#if PURR_UNITY_PHYSICS2D
            || typeof(T) == typeof(PurrRigidbody2D)
            || typeof(T) == typeof(PurrCharacterController2D)
#endif
#if PURR_UNITY_PHYSICS && PURR_UNITY_VEHICLES
            || typeof(T) == typeof(PurrWheelCollider)
            || typeof(T) == typeof(PurrCar)
#endif
            ;

        [Preserve]
        public PurrComponentCodec()
        {
        }

        protected override T Found(IntPtr at, T had)
        {
            if (body) return IdentityWeave.ReferBody(at, 0, had);
            var view = PurrGameObjectCodec.View(at);
            if (ReferenceEquals(view, null)) return null;
            return view.transform is T place ? place : view.TryGetComponent<T>(out var found) ? found : null;
        }

        protected override void Name(IntPtr at, T named) => IdentityWeave.NameBody(at, 0, named);
    }

    // A ScriptableObject's asset, by the number of its row in the build, 1, 2 or 4 bytes wide
    internal sealed unsafe class PurrRowCodec<T> : PurrCodec<T> where T : ScriptableObject
    {
        [Preserve]
        public PurrRowCodec(int size)
        {
            Size = size;
        }

        internal override T Read(byte* at, PurrPacket packet, PurrRunner runner, T had) => at != null ? IdentityWeave.Row<T>((IntPtr)at, Size << 24) : null;

        internal override void Write(in T value, byte* at, PurrLocalWriter writer, int offset)
        {
            var row = IdentityWeave.RowOf(value);
            if (Size == 1) *at = (byte)row;
            else if (Size == 2) *(ushort*)at = (ushort)row;
            else *(int*)at = (int)row;
        }

        internal override bool Same(in T a, in T b) => ReferenceEquals(a, b);
    }

    internal sealed unsafe class PurrGameObjectCodec : PurrReferenceCodec<GameObject>
    {
        [Preserve]
        public PurrGameObjectCodec()
        {
        }

        internal static Component View(IntPtr at)
        {
            var entity = UnsafeUtility.ReadArrayElement<Entity>((void*)at, 0);
            return entity == default ? null : IdentityHost.Current?.ViewObject(entity, out _);
        }

        protected override GameObject Found(IntPtr at, GameObject had)
        {
            var view = View(at);
            return ReferenceEquals(view, null) ? null : view.gameObject;
        }

        protected override void Name(IntPtr at, GameObject named) => IdentityWeave.NameBody(at, 0, named != null ? named.transform : null);
    }
}
