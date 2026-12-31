// A simulated class's [View] and [On<T>, Local] methods in Unity: plain C# on its object, which
// the lowering writes no Purr for. The post-processor writes a static call of each into the class, which hands the
// method what it takes (the event, the entity's components and the match's singletons as this frame has them,
// another class on its object, the entity), and says each here as the assembly loads
// (Editor/CodeGen/IdentityWeaver.Views.cs). The runtime calls them (Runtime/CSharp/PurrViews.cs): a [View] at the end
// of every frame for each object of its class that shows an entity and is on, an [On<T>, Local] as this machine hears
// its event, for the object of the entity it was sent to, or for every object of its class where it was sent to none.
// A static [View] is plain C# too, called once a frame after those, handed the match's singletons and this machine's.

using System;
using System.Collections.Generic;
using System.ComponentModel;

namespace PurrNet.Cheetah
{
    /// <summary>Calls a simulated class's <c>[View]</c> method. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate void IdentityView(SimulatedIdentity one);

    /// <summary>Calls a simulated class's <c>[On&lt;T&gt;, Local]</c> method. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate void IdentityHeard<T>(SimulatedIdentity one, T heard);

    /// <summary>
    /// Calls a simulated class's <c>[OnChanged(nameof(field)), Local]</c> method. Generated code only.
    /// </summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate void IdentityChanged(SimulatedIdentity one, ref ShownValues values);

    /// <summary>Calls a static <c>[View]</c> once per frame. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate void IdentityStaticView();

    /// <summary>
    /// Plays a class's static <c>[ViewCall]</c> methods by the number a call sends. False for a number the class
    /// hasn't. Generated code only.
    /// </summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate bool IdentityViewCalls(int line, ref ShownValues values);

    /// <summary>Calls a static <c>[View]</c> for each matching entity. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate void IdentityStaticEach(IdentityEntities each);

    /// <summary>The entities a static <c>[View]</c> runs for this frame. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public abstract class IdentityEntities
    {
        /// <summary>
        /// Moves to the next entity and the object that shows it, which is null for a component struct.
        /// </summary>
        public abstract bool Next(out SimulatedIdentity one, out Entity entity);

        // From the first again, this frame's
        internal abstract void Begin();
    }

    // A component's rows this frame (Match.FindAll<T>)
    internal sealed class IdentityFound<T> : IdentityEntities
    {
        Found<T> found;
        int at;

        internal override void Begin()
        {
            found = FoundRows.ViewRows<T>();
            at = 0;
        }

        public override bool Next(out SimulatedIdentity one, out Entity entity)
        {
            one = null;
            if (at >= found.Count)
            {
                entity = default;
                return false;
            }
            entity = found.Entity(at++);
            return true;
        }
    }

    // A component's rows of the world the server confirmed this frame: a static [View] whose components are all
    // [Verified] goes through the confirmed world's entities
    internal sealed class IdentityFoundVerified<T> : IdentityEntities where T : struct
    {
        readonly List<Entity> rows = new List<Entity>();
        int at;

        internal override void Begin()
        {
            rows.Clear();
            at = 0;
            var host = IdentityHost.Current;
            var type = host != null ? host.TypeOf(typeof(T)) : -1;
            if (type >= 0) host.VerifiedRows(type, rows);
        }

        public override bool Next(out SimulatedIdentity one, out Entity entity)
        {
            one = null;
            if (at >= rows.Count)
            {
                entity = default;
                return false;
            }
            entity = rows[at++];
            return true;
        }
    }

    // The objects of a simulated class and the classes under it that show an entity and are on, as a class's [View]
    // runs for: the classes the runtime found (Runtime/CSharp/PurrViews.cs)
    internal sealed class IdentityObjects : IdentityEntities
    {
        internal IdentityClass[] Classes = Array.Empty<IdentityClass>();
        int c, i;

        internal override void Begin() => c = i = 0;

        public override bool Next(out SimulatedIdentity one, out Entity entity)
        {
            // A view's own code may let objects go as it runs: the class's list is read again each time
            for (; c < Classes.Length; c++, i = 0)
            {
                var of = Classes[c];
                while (i < of.Count)
                {
                    var shown = of.Shown[i++];
                    if (ReferenceEquals(shown, null) || shown.lost || !shown.isActiveAndEnabled) continue;
                    one = shown;
                    entity = shown.entity;
                    return true;
                }
            }
            one = null;
            entity = default;
            return false;
        }
    }

    // One [View]: the class it is declared in (its objects and those of the classes under it run it) and the call
    internal sealed class IdentityViewing
    {
        internal Type Class;
        internal string Method;
        internal IdentityView Call;
        internal int Pass;                              // Its plain pass (IdentityWeave.Ordered)
        internal string[] After = Array.Empty<string>(); // ...the plain views it comes after, "Class.Method" by full name
    }

    // One static [View]: the class it is declared in, and the call: once a frame (`Call`), or with the entities it goes
    // through (`Each`, over the component or the simulated class `Over`)
    internal sealed class IdentityStaticViewing
    {
        internal Type Class;
        internal string Method;
        internal IdentityStaticView Call;
        internal IdentityStaticEach Each;
        internal Type Over;
        internal IdentityEntities Entities;
        internal int Pass;                              // As a class's [View]'s (IdentityWeave.Ordered)
        internal string[] After = Array.Empty<string>();

        internal void Run()
        {
            if (Call != null)
            {
                Call();
                return;
            }
            Entities.Begin();
            Each(Entities);
        }
    }

    // Reads one event type's values from the frame's packet: the runtime's, taken once a game by what hears the event
    // (IdentityHost.HeardOf), so an event heard asks the host nothing by its type
    internal abstract class HeardReader<T>
    {
        internal abstract T Read(IntPtr bytes, uint size);
    }

    // Reads the component `T` of one entity from the frame's packet: false, `value` as it was, where it has none
    internal abstract class ValueReader<T> where T : struct
    {
        internal abstract bool Read(Entity entity, ref T value);

        // ...of the entity `one` shows, which its object knows the place of
        internal abstract bool Read(SimulatedIdentity one, ref T value);
    }

    internal static class IdentityValues<T> where T : struct
    {
        static IdentityHost of;
        static ValueReader<T> reader;

        internal static ValueReader<T> Of(IdentityHost host)
        {
            if (ReferenceEquals(of, host)) return reader;
            reader = host.ValuesOf<T>();
            of = host;
            return reader;
        }
    }

    // One [On<T>, Local]: its class, the event, whether it waits for the server to confirm the tick, and the call. What
    // was heard is read from its bytes once (HeardReader), and handed to each object that hears it.
    internal abstract class IdentityHearing
    {
        internal Type Class;
        internal string Method;
        internal bool Verified;
        internal abstract Type Event { get; }

        // The running game's type of the event, and its bytes: -1 for one it hasn't
        internal abstract int Find(IdentityHost host, out uint size);

        // What was heard, from its bytes in the frame's packet, for the calls that follow
        internal abstract void Read(IntPtr bytes, uint size);

        internal abstract void Call(SimulatedIdentity one);

        // Lets go of what was read, once its calls are made
        internal abstract void Forget();
    }

    internal sealed class IdentityHearing<T> : IdentityHearing
    {
        internal IdentityHeard<T> Calls;
        HeardReader<T> reader;
        T heard;

        internal override Type Event => typeof(T);

        internal override int Find(IdentityHost host, out uint size)
        {
            reader = host.HeardOf<T>();
            return host.EventOf<T>(out size);
        }

        internal override void Read(IntPtr bytes, uint size) => heard = reader.Read(bytes, size);
        internal override void Call(SimulatedIdentity one) => Calls(one, heard);
        internal override void Forget() => heard = default;
    }

    internal sealed class IdentityHearingChanged : IdentityHearing
    {
        internal string EventName;
        internal IdentityChanged Calls;
        int[] at, shapes;
        ShownValues current;

        internal override Type Event => typeof(ShownValues);
        internal override int Find(IdentityHost host, out uint size) => host.ChangedEventOf(EventName, out size, out at, out shapes);
        internal override void Read(IntPtr bytes, uint size) => current = new ShownValues(bytes, at, null, shapes);
        internal override void Call(SimulatedIdentity one) => Calls(one, ref current);
        internal override void Forget() => current = default;
    }

    public static partial class IdentityWeave
    {
        internal static readonly List<IdentityViewing> Views = new List<IdentityViewing>();
        internal static readonly List<IdentityHearing> Hearings = new List<IdentityHearing>();
        internal static readonly List<IdentityStaticViewing> StaticViews = new List<IdentityStaticViewing>();

        // The static [ViewCall]s, by the number a call of one sends: the class's generated `Purr__Called`, which
        // plays it (PurrShown, a made event that names no entity)
        internal static readonly Dictionary<int, IdentityViewCalls> ViewCalls = new Dictionary<int, IdentityViewCalls>();

        /// <summary>
        /// Registers a static <c>[ViewCall]</c> method: the number its calls send, and what plays it.
        /// </summary>
        public static void ViewCall(Type type, int line, IdentityViewCalls plays)
        {
            if (ViewCalls.TryGetValue(line, out var said) && said.Method == plays.Method) return; // Said again
            ViewCalls[line] = plays;
            Version++;
        }

        /// <summary>Registers a static <c>[View]</c> that runs once per frame, after the objects' views.</summary>
        public static void StaticView(Type type, string method, IdentityStaticView view)
        {
            for (var i = 0; i < StaticViews.Count; i++)
            {
                if (StaticViews[i].Class == type && StaticViews[i].Call.Method == view.Method) return; // Said again, as View
            }
            StaticViews.Add(new IdentityStaticViewing { Class = type, Method = method, Call = view });
            Version++;
        }

        /// <summary>
        /// Registers a static <c>[View]</c> that runs for each entity with component <typeparamref name="T"/>.
        /// </summary>
        public static void StaticViewOver<T>(Type type, string method, IdentityStaticEach each) =>
            StaticEach(type, method, each, typeof(T), new IdentityFound<T>());

        /// <summary>
        /// Registers a static <c>[View]</c> that runs for each entity the server confirmed with component <typeparamref
        /// name="T"/>.
        /// </summary>
        public static void StaticViewOverVerified<T>(Type type, string method, IdentityStaticEach each) where T : struct =>
            StaticEach(type, method, each, typeof(T), new IdentityFoundVerified<T>());

        /// <summary>
        /// Registers a static <c>[View]</c> that runs for each object of class <typeparamref name="T"/> that shows an
        /// entity.
        /// </summary>
        public static void StaticViewOn<T>(Type type, string method, IdentityStaticEach each) where T : SimulatedIdentity =>
            StaticEach(type, method, each, typeof(T), new IdentityObjects());

        static void StaticEach(Type type, string method, IdentityStaticEach each, Type over, IdentityEntities entities)
        {
            for (var i = 0; i < StaticViews.Count; i++)
            {
                if (StaticViews[i].Class == type && StaticViews[i].Each != null && StaticViews[i].Each.Method == each.Method) return;
            }
            StaticViews.Add(new IdentityStaticViewing { Class = type, Method = method, Each = each, Over = over, Entities = entities });
            Version++;
        }

        // How many native passes the running game's assemblies said they have past the frame's own: the most of them
        internal static int NativePasses;

        /// <summary>
        /// Sets the pass a <c>[View]</c> runs in and the views it runs after, as a space-separated list of
        /// "Class.Method" names.
        /// </summary>
        public static void Ordered(Type type, string method, int pass, string after)
        {
            var follows = string.IsNullOrEmpty(after) ? Array.Empty<string>() : after.Split(' ');
            for (var i = 0; i < Views.Count; i++)
            {
                if (Views[i].Class != type || Views[i].Method != method) continue;
                Views[i].Pass = pass;
                Views[i].After = follows;
            }
            for (var i = 0; i < StaticViews.Count; i++)
            {
                if (StaticViews[i].Class != type || StaticViews[i].Method != method) continue;
                StaticViews[i].Pass = pass;
                StaticViews[i].After = follows;
            }
            Version++;
        }

        /// <summary>Sets how many extra <c>[View, Native]</c> passes the assembly's game has.</summary>
        public static void Passes(int count)
        {
            if (count > NativePasses) NativePasses = count;
        }

        /// <summary>Logs an exception from a static <c>[View]</c> and lets the next entity run.</summary>
        public static void Threw(Exception thrown) => global::UnityEngine.Debug.LogException(thrown);

        /// <summary>Whether this machine's player owns <paramref name="entity"/> this frame.</summary>
        public static bool Owns(Entity entity)
        {
            var host = IdentityHost.Current;
            if (host == null || entity == default) return false;
            var local = host.LocalPlace();
            return local != 0 && host.OwnerPlace(entity) == local;
        }

        /// <summary>The physics body or animator on the object that shows <paramref name="entity"/>, or null.</summary>
        public static T OwnAt<T>(SimulatedIdentity one, Entity entity) where T : global::UnityEngine.Component
        {
            if (ReferenceEquals(one, null))
            {
                var host = IdentityHost.Current;
                if (host == null) return null;
                var view = host.ViewObject(entity, out var beside);
                if (beside != null)
                    for (var i = 0; i < beside.Length; i++)
                        if (!ReferenceEquals(beside[i], null) && !beside[i].lost) return Own<T>(beside[i]);
                // (a second link of an object is an entity that no GameObject shows)
                return ReferenceEquals(view, null) ? host.BodyOn<T>(entity) : view.GetComponent<T>();
            }
            return Own<T>(one);
        }

        /// <summary>Writes back a singleton that a static <c>[View]</c> took by <c>ref</c>.</summary>
        public static void SetSingle<T>(T value) where T : struct => IdentityHost.Current?.SetSingle(value);

        /// <summary>Registers a <c>[View]</c> that runs every frame for each object of the class.</summary>
        public static void View(Type type, string method, IdentityView view)
        {
            for (var i = 0; i < Views.Count; i++)
            {
                if (Views[i].Class == type && Views[i].Call.Method == view.Method) return; // Said again, where Play starts with the last one's statics kept
            }
            Views.Add(new IdentityViewing { Class = type, Method = method, Call = view });
            Version++;
        }

        /// <summary>
        /// Registers an <c>[On&lt;T&gt;, Local]</c> method. If <paramref name="verified"/>, it runs once the server
        /// confirms the event.
        /// </summary>
        public static void Heard<T>(Type type, string method, bool verified, IdentityHeard<T> heard)
        {
            for (var i = 0; i < Hearings.Count; i++)
            {
                if (Hearings[i].Class == type && Hearings[i] is IdentityHearing<T> said && said.Calls.Method == heard.Method) return;
            }
            Hearings.Add(new IdentityHearing<T> { Class = type, Method = method, Verified = verified, Calls = heard });
            Version++;
        }

        /// <summary>
        /// Registers an <c>[OnChanged(nameof(field)), Local]</c> method. If <paramref name="verified"/>, it runs once
        /// the server confirms the change.
        /// </summary>
        public static void Changed(Type type, string method, string eventName, bool verified, IdentityChanged heard)
        {
            for (var i = 0; i < Hearings.Count; i++)
            {
                if (Hearings[i].Class == type && Hearings[i] is IdentityHearingChanged said && said.Calls.Method == heard.Method) return;
            }
            Hearings.Add(new IdentityHearingChanged { Class = type, Method = method, EventName = eventName, Verified = verified, Calls = heard });
            Version++;
        }

        /// <summary>
        /// The match's singleton <typeparamref name="T"/> this frame, or default if no game is running.
        /// </summary>
        public static T Single<T>() where T : struct
        {
            var host = IdentityHost.Current;
            return host == null ? default : host.Single<T>();
        }

        /// <summary>
        /// The match's singleton <typeparamref name="T"/> as the server confirmed it, or default if nothing is
        /// confirmed yet.
        /// </summary>
        public static T SingleVerified<T>() where T : struct
        {
            var host = IdentityHost.Current;
            return host == null ? default : host.SingleVerified<T>();
        }

        /// <summary>
        /// Reads the component <typeparamref name="T"/> of <paramref name="entity"/> as the server confirmed it. False
        /// if it isn't confirmed yet.
        /// </summary>
        public static bool TryReadVerified<T>(Entity entity, out T found) where T : struct
        {
            found = default;
            var host = IdentityHost.Current;
            return host != null && entity != default && host.FindVerified(entity, ref found);
        }
    }
}
