// Plain-C# local and server-verified event subscriptions:
//
//   - World / global / any-event subscriptions through PurrEvents.Subscribe<T> / Unsubscribe<T>, so plain
//     MonoBehaviours (HUD, AudioManager, analytics) hear predicted or server-verified match events directly without
//     forwarding through a SimulatedIdentity;
//   - Entity-targeted subscriptions through SimulatedIdentity.Subscribe<T> / Unsubscribe<T>, and in Unity a .purr
//     component's (`target.Subscribe<Hit>(Flash)`), hearing only events sent to that entity (and hearing
//     Destroyed/Hidden before a pooled GameObject is deactivated and unbound).
//
// `T` is an event's struct, or in Unity the class PurrNet.Cheetah.Authoring has of a .purr file's (PurrEvent).
//
// Each event type T has one closed generic channel (IdentityEventChannel<T>), so reading and dispatching T never
// boxes T and allocates nothing per frame. Subscribers are held in copy-on-write arrays, so subscribing or
// unsubscribing inside a callback is safe. Active channels drive PurrRunner's purr_embed_view_want dynamically
// (IdentityEvents.Version), so zero event data is serialized when nothing subscribes to T.

using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.CompilerServices;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Subscribes plain C# to match events on this machine. Handlers run as soon as an event is predicted, or with
    /// <c>verified: true</c>, once the server confirms it. Subscribe in <c>OnEnable</c> and unsubscribe in
    /// <c>OnDisable</c>.
    /// </summary>
    public static class PurrEvents
    {
        /// <summary>Calls <paramref name="handler"/> for each <typeparamref name="T"/> sent in the match.</summary>
        public static void Subscribe<T>(Action<T> handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.SubscribeGlobal(handler, verified);
        }

        /// <summary>Stops calling <paramref name="handler"/> for <typeparamref name="T"/>.</summary>
        public static void Unsubscribe<T>(Action<T> handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.UnsubscribeGlobal(handler, verified);
        }

        /// <summary>Calls <paramref name="handler"/> for each <typeparamref name="T"/> sent in the match.</summary>
        public static void Subscribe<T>(Action handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.SubscribeGlobal(handler, verified);
        }

        /// <summary>Stops calling <paramref name="handler"/> for <typeparamref name="T"/>.</summary>
        public static void Unsubscribe<T>(Action handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.UnsubscribeGlobal(handler, verified);
        }

#if UNITY_5_3_OR_NEWER
        /// <summary>
        /// Calls <paramref name="handler"/> for each <typeparamref name="T"/> sent to the entity of
        /// <paramref name="target"/>, as predicted, or with <c>verified: true</c>, once the server confirms it. It is
        /// unsubscribed when the object stops showing the entity.
        /// </summary>
        public static void Subscribe<T>(this global::PurrNet.Cheetah.Unity.PurrComponent target, Action<T> handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.SubscribeEntity(Given(target), handler, verified);
        }

        /// <summary>Stops calling <paramref name="handler"/> for <typeparamref name="T"/> on this entity.</summary>
        public static void Unsubscribe<T>(this global::PurrNet.Cheetah.Unity.PurrComponent target, Action<T> handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null || target is null) return;
            IdentityEventChannel<T>.Instance.UnsubscribeEntity(target, handler, verified);
        }

        /// <summary>Calls <paramref name="handler"/> for each <typeparamref name="T"/> sent to this entity.</summary>
        public static void Subscribe<T>(this global::PurrNet.Cheetah.Unity.PurrComponent target, Action handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.SubscribeEntity(Given(target), handler, verified);
        }

        /// <summary>Stops calling <paramref name="handler"/> for <typeparamref name="T"/> on this entity.</summary>
        public static void Unsubscribe<T>(this global::PurrNet.Cheetah.Unity.PurrComponent target, Action handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null || target is null) return;
            IdentityEventChannel<T>.Instance.UnsubscribeEntity(target, handler, verified);
        }

        // One not set in the Inspector, or destroyed, hears nothing: said at the line, as Unity says it of any other call
        static global::PurrNet.Cheetah.Unity.PurrComponent Given(global::PurrNet.Cheetah.Unity.PurrComponent target)
        {
            if (target is null) throw new ArgumentNullException(nameof(target), "Subscribe was called on a component that isn't set. Drag the object into the field in the Inspector.");
            _ = target.gameObject; // Unity's own exception, for one destroyed
            return target;
        }
#endif
    }

    public abstract partial class SimulatedIdentity
    {
        // Channels this instance currently has entity-targeted subscriptions on: null when none, so unbinding an
        // entity with no subscriptions costs one null check, and cleaning up a pooled/destroyed one is O(its types).
        [NonSerialized] internal List<IdentityEventChannel> subscribedChannels;

        /// <summary>
        /// Calls <paramref name="handler"/> for each <typeparamref name="T"/> sent to this entity, as predicted, or
        /// with <c>verified: true</c>, once the server confirms it. It is unsubscribed when the object stops showing
        /// the entity.
        /// </summary>
        public void Subscribe<T>(Action<T> handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.SubscribeEntity(this, handler, verified);
        }

        /// <summary>Stops calling <paramref name="handler"/> for <typeparamref name="T"/> on this entity.</summary>
        public void Unsubscribe<T>(Action<T> handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.UnsubscribeEntity(this, handler, verified);
        }

        /// <summary>Calls <paramref name="handler"/> for each <typeparamref name="T"/> sent to this entity.</summary>
        public void Subscribe<T>(Action handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.SubscribeEntity(this, handler, verified);
        }

        /// <summary>Stops calling <paramref name="handler"/> for <typeparamref name="T"/> on this entity.</summary>
        public void Unsubscribe<T>(Action handler, bool verified = false) where T : IEvent, new()
        {
            if (handler == null) return;
            IdentityEventChannel<T>.Instance.UnsubscribeEntity(this, handler, verified);
        }
    }

    // Reference-identity comparer for the objects subscribed on (a SimulatedIdentity, a PurrComponent): avoids
    // UnityEngine.Object.Equals/GetHashCode native bridge calls and never treats a destroyed MonoBehaviour as equal to null.
    internal sealed class IdentityReferenceComparer : IEqualityComparer<object>
    {
        internal static readonly IdentityReferenceComparer Instance = new IdentityReferenceComparer();

        bool IEqualityComparer<object>.Equals(object x, object y) => ReferenceEquals(x, y);
        int IEqualityComparer<object>.GetHashCode(object obj) => RuntimeHelpers.GetHashCode(obj);
    }

    // One event type's plain-C# subscribers (global and entity-targeted, predicted and verified). Closed generic
    // IdentityEventChannel<T> reads T from packet bytes once per record without boxing and dispatches without
    // per-frame allocations.
    internal abstract class IdentityEventChannel
    {
        internal abstract Type EventType { get; }
        internal abstract bool HasAny { get; }
        internal abstract bool HasGlobal(bool verified);
        internal abstract bool HasEntity(bool verified);

        internal abstract int Find(IdentityHost host, out uint size);
        internal abstract void Read(IntPtr bytes, uint size);
        internal abstract void DispatchGlobal(bool verified);
        internal abstract void DispatchEntity(SimulatedIdentity[] beside, bool verified);
        internal abstract void DispatchTo(object one, bool verified); // ...on one object, whatever its class
        internal abstract void Forget();

        internal abstract void Remove(object one);
        internal abstract void ClearEntities();
        internal abstract void ClearAll();
    }

    internal sealed class IdentityEventChannel<T> : IdentityEventChannel where T : IEvent, new()
    {
        internal static readonly IdentityEventChannel<T> Instance = Register();

        Delegate[] globalPredicted = Array.Empty<Delegate>();
        Delegate[] globalVerified = Array.Empty<Delegate>();
        Dictionary<object, Delegate[]> entityPredicted;
        Dictionary<object, Delegate[]> entityVerified;
        int entityPredictedCount, entityVerifiedCount;
        HeardReader<T> reader;
        T heard;

        static IdentityEventChannel<T> Register()
        {
            var channel = new IdentityEventChannel<T>();
            IdentityEvents.Register(channel);
            return channel;
        }

        internal override Type EventType => typeof(T);

        internal override bool HasAny =>
            globalPredicted.Length > 0 || globalVerified.Length > 0 || entityPredictedCount > 0 || entityVerifiedCount > 0;

        internal override bool HasGlobal(bool verified) =>
            (verified ? globalVerified : globalPredicted).Length > 0;

        internal override bool HasEntity(bool verified) =>
            (verified ? entityVerifiedCount : entityPredictedCount) > 0;

        internal void SubscribeGlobal(Delegate handler, bool verified)
        {
            var had = HasAny;
            IdentityEvents.Verified |= verified;
            if (verified) globalVerified = Add(globalVerified, handler);
            else globalPredicted = Add(globalPredicted, handler);
            if (!had) IdentityEvents.Activated();
        }

        internal void UnsubscribeGlobal(Delegate handler, bool verified)
        {
            var had = HasAny;
            bool removed;
            if (verified) removed = Remove(ref globalVerified, handler);
            else removed = Remove(ref globalPredicted, handler);
            if (removed && had && !HasAny) IdentityEvents.Deactivated();
        }

        internal void SubscribeEntity(object one, Delegate handler, bool verified)
        {
            var had = HasAny;
            var hadOnIt = HasOn(one);
            IdentityEvents.Verified |= verified;
            var map = verified
                ? (entityVerified ??= new Dictionary<object, Delegate[]>(IdentityReferenceComparer.Instance))
                : (entityPredicted ??= new Dictionary<object, Delegate[]>(IdentityReferenceComparer.Instance));
            if (map.TryGetValue(one, out var existing)) map[one] = Add(existing, handler);
            else map[one] = new[] { handler };
            if (verified) entityVerifiedCount++;
            else entityPredictedCount++;
            if (!hadOnIt) IdentityEvents.KeptOn(one).Add(this);
            if (!had) IdentityEvents.Activated();
        }

        internal void UnsubscribeEntity(object one, Delegate handler, bool verified)
        {
            var map = verified ? entityVerified : entityPredicted;
            if (map == null || !map.TryGetValue(one, out var existing)) return;
            var had = HasAny;
            if (!Remove(ref existing, handler)) return;
            if (existing.Length == 0) map.Remove(one);
            else map[one] = existing;
            if (verified) entityVerifiedCount--;
            else entityPredictedCount--;
            if (!HasOn(one)) IdentityEvents.On(one)?.Remove(this);
            if (had && !HasAny) IdentityEvents.Deactivated();
        }

        bool HasOn(object one) =>
            (entityPredicted != null && entityPredicted.ContainsKey(one)) ||
            (entityVerified != null && entityVerified.ContainsKey(one));

        internal override int Find(IdentityHost host, out uint size)
        {
            reader = host.HeardOf<T>();
            return host.EventOf<T>(out size);
        }

        internal override void Read(IntPtr bytes, uint size) => heard = reader.Read(bytes, size);

        internal override void Forget() => heard = default;

        internal override void DispatchGlobal(bool verified)
        {
            var list = verified ? globalVerified : globalPredicted;
            if (list.Length == 0) return;
            var value = heard;
            for (var i = 0; i < list.Length; i++) Invoke(list[i], value, null);
        }

        internal override void DispatchEntity(SimulatedIdentity[] beside, bool verified)
        {
            for (var b = 0; b < beside.Length; b++)
            {
                var one = beside[b];
                if (!ReferenceEquals(one, null) && !one.lost) DispatchTo(one, verified);
            }
        }

        internal override void DispatchTo(object one, bool verified)
        {
            var map = verified ? entityVerified : entityPredicted;
            if (map == null || !map.TryGetValue(one, out var list)) return;
            var value = heard;
            for (var i = 0; i < list.Length; i++) Invoke(list[i], value, one);
        }

        static void Invoke(Delegate handler, in T value, object context)
        {
            IdentityEvents.Dispatched++;
            try
            {
                if (handler is Action<T> typed) typed(value);
                else if (handler is Action plain) plain();
            }
            catch (Exception thrown)
            {
                IdentityEvents.ReportException(thrown, context);
            }
        }

        internal override void Remove(object one)
        {
            var had = HasAny;
            if (entityPredicted != null && entityPredicted.TryGetValue(one, out var pred))
            {
                entityPredicted.Remove(one);
                entityPredictedCount -= pred.Length;
            }
            if (entityVerified != null && entityVerified.TryGetValue(one, out var ver))
            {
                entityVerified.Remove(one);
                entityVerifiedCount -= ver.Length;
            }
            if (had && !HasAny) IdentityEvents.Deactivated();
        }

        internal override void ClearEntities()
        {
            if (entityPredictedCount == 0 && entityVerifiedCount == 0) return;
            var had = HasAny;
            if (entityPredicted != null)
            {
                foreach (var one in entityPredicted.Keys) IdentityEvents.On(one)?.Clear();
                entityPredicted.Clear();
                entityPredictedCount = 0;
            }
            if (entityVerified != null)
            {
                foreach (var one in entityVerified.Keys) IdentityEvents.On(one)?.Clear();
                entityVerified.Clear();
                entityVerifiedCount = 0;
            }
            if (had && !HasAny) IdentityEvents.Deactivated();
        }

        internal override void ClearAll()
        {
            ClearEntities();
            var had = HasAny;
            globalPredicted = Array.Empty<Delegate>();
            globalVerified = Array.Empty<Delegate>();
            heard = default;
            if (had) IdentityEvents.Deactivated();
        }

        static Delegate[] Add(Delegate[] current, Delegate item)
        {
            var next = new Delegate[current.Length + 1];
            if (current.Length > 0) Array.Copy(current, next, current.Length);
            next[current.Length] = item;
            return next;
        }

        static bool Remove(ref Delegate[] current, Delegate item)
        {
            var at = Array.LastIndexOf(current, item);
            if (at < 0) return false;
            if (current.Length == 1)
            {
                current = Array.Empty<Delegate>();
                return true;
            }
            var next = new Delegate[current.Length - 1];
            if (at > 0) Array.Copy(current, next, at);
            if (at < next.Length) Array.Copy(current, at + 1, next, at, next.Length - at);
            current = next;
            return true;
        }
    }

    // Registry of all plain-C# event channels, read by PurrViews and PurrRunner.SendReads.
    internal static class IdentityEvents
    {
        internal static readonly List<IdentityEventChannel> Channels = new List<IdentityEventChannel>();

        // Moves whenever an event type gains its first active subscriber or loses its last, or subscriptions reset.
        internal static int Version { get; private set; }
        internal static int ActiveCount { get; private set; }
        // Whether anything subscribed to confirmed events since subscriptions were last reset
        internal static bool Verified;
        // Count of plain-C# subscription callbacks invoked, for tests.
        internal static int Dispatched;

        // Hooked by the Unity runtime (PurrViews) to log to Unity's Console; tests may replace it.
        internal static Action<Exception, object> OnException;

        internal static void Register(IdentityEventChannel channel)
        {
            Channels.Add(channel);
        }

        internal static void Touch<T>() where T : IEvent, new()
        {
            _ = IdentityEventChannel<T>.Instance;
        }

        internal static void Activated()
        {
            ActiveCount++;
            Version++;
        }

        internal static void Deactivated()
        {
            if (ActiveCount > 0) ActiveCount--;
            Version++;
        }

        internal static void ReportException(Exception thrown, object context)
        {
            OnException?.Invoke(thrown, context);
        }

        // The channels with subscriptions on `one`, which the object itself keeps: null for one nothing subscribed on
        internal static List<IdentityEventChannel> On(object one)
        {
#if UNITY_5_3_OR_NEWER
            if (one is global::PurrNet.Cheetah.Unity.PurrComponent component) return component.Subscribed as List<IdentityEventChannel>;
#endif
            return (one as SimulatedIdentity)?.subscribedChannels;
        }

        internal static List<IdentityEventChannel> KeptOn(object one)
        {
            if (On(one) is List<IdentityEventChannel> had) return had;
            var kept = new List<IdentityEventChannel>();
#if UNITY_5_3_OR_NEWER
            if (one is global::PurrNet.Cheetah.Unity.PurrComponent component)
            {
                component.Subscribed = kept;
                global::PurrNet.Cheetah.Unity.PurrComponent.Unsubscribe = Clear; // As it is destroyed
                return kept;
            }
#endif
            ((SimulatedIdentity)one).subscribedChannels = kept;
            return kept;
        }

        // Clears all subscriptions on `one` (called as it stops showing its entity, after ViewsLeaving, or is destroyed).
        internal static void Clear(object one)
        {
            var list = On(one);
            if (list == null || list.Count == 0) return;
            for (var i = list.Count - 1; i >= 0; i--) list[i].Remove(one);
            list.Clear();
        }

        // Clears all entity-targeted subscriptions across all channels (called when a match stops).
        internal static void ClearAllEntities()
        {
            for (var i = 0; i < Channels.Count; i++) Channels[i].ClearEntities();
        }

        // Clears all global and entity-targeted subscriptions (called on Play start without domain reload).
        internal static void ResetAll()
        {
            for (var i = 0; i < Channels.Count; i++) Channels[i].ClearAll();
            ActiveCount = 0;
            Dispatched = 0;
            Verified = false;
            Version++;
        }
    }

    public static partial class IdentityWeave
    {
        /// <summary>Registers event type <typeparamref name="T"/> for IL2CPP. Called by generated code only.</summary>
        [EditorBrowsable(EditorBrowsableState.Never)]
        public static void Subscribed<T>() where T : IEvent, new()
        {
            IdentityEvents.Touch<T>();
        }
    }
}
