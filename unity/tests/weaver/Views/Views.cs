// A simulated class's [View] and [On, Local] methods: plain C# on its object, which the runtime calls (a [View] each
// frame, an [On, Local] as this machine hears its event) with what each takes as the frame has it. Weaver.Views.identities.json
// beside it is what the lowering would have written of it.

using PurrNet.Cheetah;

namespace Views
{
    public struct Hit : IEvent
    {
        public int amount;
    }

    public struct Owner : IComponent
    {
        public int seat;
    }

    public struct Clock : ISingleton
    {
        public int ticks;
    }

    // What the methods were handed, for the tests: plain C# of no simulated class
    public static class Seen
    {
        public static int Shows, Glows, Hits, Confirmed, Pings;
        public static int Spawned, Destroyed, Shown, Hidden;
        public static int Brightness, Seat, Ticks, Amount;
        public static Bell Bell;
        public static int Speeds;
        public static PurrRigidbody Body;
        public static Entity Self;
        public static int Boards, BoardTicks, Lamps, Seats;
        public static int Drift, DriftTicks, Settled, Steadies, SteadySeat, SteadyTicks;
        public static bool InvalidLookups;
    }

    public class Lamp : SimulatedIdentity
    {
        public int brightness;
        public int unread;

        [Simulate]
        void Dim()
        {
            if (TryGetComponent(out Owner holder)) brightness = holder.seat;
            brightness--;
        }

        // Reads the class's own field, which each frame stores for it
        [View]
        void Show()
        {
            Seen.Shows++;
            Seen.Brightness = brightness;
            if (Seen.InvalidLookups)
            {
                TryGetComponent(out Owner holder);
                gameObject.GetComponent<Owner>();
            }
        }

        // Handed a component of the entity's (`in`), a singleton, another class on its object and the entity
        [View]
        void Glow(in Owner owner, Clock clock, Bell bell, Entity self)
        {
            Seen.Glows++;
            Seen.Seat = owner.seat;
            Seen.Ticks = clock.ticks;
            Seen.Bell = bell;
            Seen.Self = self;
        }

        [On<Hit>, Local]
        void ShowHit(Hit hit)
        {
            Seen.Hits++;
            Seen.Amount = hit.amount;
        }

        [On<Hit>, Local]
        void ShowConfirmed([Verified] in Hit hit)
        {
            Seen.Confirmed++;
            Seen.Amount = hit.amount;
        }

        [On<Hit>, Local, Verified]
        void Ping()
        {
            Seen.Pings++;
        }

        [On<Events.Spawned>, Local]
        void OnSpawned()
        {
            Seen.Spawned++;
        }

        [On<Events.Destroyed>, Local]
        void OnDestroyed(Events.Destroyed e)
        {
            Seen.Destroyed++;
        }

        [On<Events.Shown>, Local, Verified]
        void OnShown()
        {
            Seen.Shown++;
        }

        [On<Events.Hidden>, Local]
        void OnHidden([Verified] in Events.Hidden h)
        {
            Seen.Hidden++;
        }
    }

    public class Bell : SimulatedIdentity
    {
        public int rung;
    }

    // Plain C# subscribing to match events directly: IdentityWeaver emits IdentityWeave.Subscribed<T>()
    // in Register() so every subscribed event's closed generic channel exists under IL2CPP/AOT.
    public class Hud
    {
        public Lamp lamp;
        public int count;

        public void Hook()
        {
            PurrEvents.Subscribe<Hit>(OnHit);
            PurrEvents.Subscribe<Events.PlayerJoined>(OnJoined, verified: true);
            if (lamp != null)
            {
                lamp.Subscribe<Events.Spawned>(OnLampSpawned);
                lamp.Subscribe<Events.Destroyed>(OnLampDestroyed);
            }
        }

        void OnHit(Hit h) => count += h.amount;
        void OnJoined(Events.PlayerJoined e) => count++;
        void OnLampSpawned() => count++;
        void OnLampDestroyed() => count--;
    }

    // Handed its object's own body, as a [Simulate] is: found once and kept (IdentityWeave.Own)
    public class Gauge : SimulatedIdentity
    {
        [View]
        void Speed(PurrRigidbody rb)
        {
            Seen.Speeds++;
            Seen.Body = rb;
        }
    }

    // This machine's own singleton, which a static [View] writes
    [Local]
    public struct Panel : ISingleton
    {
        public int lamps;
    }

    public struct Lit : IComponent { }

    // Static [View]s: plain C# called once a frame, handed the singletons it takes, or once for each entity that has
    // what it names, as a static [Simulate] is (the facts' `staticViews`)
    public static class Board
    {
        [View]
        static void Tally(in Clock clock, Clock again)
        {
            Seen.Boards++;
            Seen.BoardTicks = clock.ticks + again.ticks;
        }

        // Each Lamp that has an Owner and isn't Lit, this machine's: the class's object, its component, the entity,
        // another class on its object, and this machine's singleton, written back once
        [View, With(typeof(Owner)), Without(typeof(Lit)), WithOwnership, After(nameof(Tally))]
        static void Lamps(Lamp lamp, in Owner owner, Entity self, Bell bell, ref Panel panel)
        {
            Seen.Lamps++;
            Seen.Seat = owner.seat;
            Seen.Self = self;
            Seen.Bell = bell;
            panel.lamps++;
            if (owner.seat == 13) throw new System.InvalidOperationException("thirteen");
        }

        // A native view after a plain one: the native pass 1, between the plain passes (the facts' `nativePasses`)
        [View, Native, After(nameof(Lamps))]
        static void Mark() { }

        // Each entity with an Owner: a component's rows, in the plain pass after the native one
        [View, After(nameof(Mark))]
        static void Seats(in Owner owner)
        {
            Seen.Seats += owner.seat;
        }

        // As the server confirmed them ([Verified]): each entity with an Owner, its seat as predicted beside the
        // confirmed one, which an entity whose spawn isn't confirmed yet hasn't; and the confirmed singleton
        [View]
        static void Drifts(in Owner owner, [Verified] in Owner confirmed, [Verified] Clock clock)
        {
            Seen.Drift += owner.seat - confirmed.seat;
            Seen.DriftTicks = clock.ticks;
        }

        // ...and each entity the confirmed world has an Owner on, its components all [Verified]
        [View]
        static void Settles([Verified] in Owner owner, Entity self)
        {
            Seen.Settled += owner.seat;
        }

        [View]
        static void Bodies(PurrRigidbody rb)
        {
            Seen.Body = rb;
            Seen.Speeds++;
        }
    }

    // A class's [View] handed what the server confirmed: called where the confirmed world has the entity's Owner
    public class Scale : SimulatedIdentity
    {
        [View]
        void Steady([Verified] in Owner owner, [Verified] Clock clock)
        {
            Seen.Steadies++;
            Seen.SteadySeat = owner.seat;
            Seen.SteadyTicks = clock.ticks;
        }
    }

    // [ViewCall]s: plain C# that a call in simulated code plays on each machine. The
    // lowering makes each call an event with the method's number and the generator writes what plays it, in a part of
    // the class; nothing generates here, so each second part below is what the generator would have written, by hand,
    // as the facts' `shown` and `viewCalls` are what the lowering would have.

    // An object's: the simulated `Blow` names `Sound`, which stays this machine's plain C# all the same. The frame
    // stores the field it reads, and none for the one only the simulation reads.
    public partial class Horn : SimulatedIdentity
    {
        public int blown;
        public int pitch;
        public int bell;

        [Simulate]
        void Blow()
        {
            blown++;
            Sound(blown);
            Crier.Cry(blown, 0.5f);
            View(() => Ring());
        }

        // A helper only a View's lambda calls: this machine's plain C#, as the lambda is
        void Ring()
        {
            Crier.Rung = bell;
        }

        [ViewCall]
        void Sound(int times)
        {
            Crier.Sounds += times;
            Crier.Pitch = pitch;
        }
    }

    partial class Horn : IShownOnce
    {
        void Purr__Once0(int times)
        {
            this.Sound(times);
        }

        void Purr__Once1()
        {
            Ring();
        }

        const int Purr__Line0 = 41000;
        const int Purr__Line1 = 41003;

        protected bool Purr__Play(int line, ref ShownValues values)
        {
            switch (line)
            {
                case Purr__Line0:
                    this.Purr__Once0(values.Int(0));
                    return true;
                case Purr__Line1:
                    this.Purr__Once1();
                    return true;
                default:
                    return false;
            }
        }

        bool IShownOnce.PurrPlay(int line, ref ShownValues values) => this.Purr__Play(line, ref values);
    }

    // Static ones, which no object plays: the class's `Purr__Called` does, by the number a call sends
    public static partial class Crier
    {
        public static int Cries, Loud, Tolls, Sounds, Pitch, Rung;
        public static float Far;

        [ViewCall]
        public static void Cry(int loud, float far)
        {
            Cries++;
            Loud = loud;
            Far = far;
        }

        [ViewCall, Verified]
        static void Toll()
        {
            Tolls++;
        }
    }

    static partial class Crier
    {
        const int Purr__CallLine0 = 41001;
        const int Purr__CallLine1 = 41002;

        internal static bool Purr__Called(int line, ref ShownValues values)
        {
            switch (line)
            {
                case Purr__CallLine0:
                    Cry(values.Int(0), values.Float(1));
                    return true;
                case Purr__CallLine1:
                    Toll();
                    return true;
                default:
                    return false;
            }
        }
    }
}
