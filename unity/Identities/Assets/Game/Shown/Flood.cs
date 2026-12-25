using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Shown
{
    public struct Flooded : IEvent
    {
        public int count;
        public int limit;
    }

    public struct Drained : IEvent
    {
    }

    public struct Refilled : IEvent
    {
        public int limit;
    }

    // ...which each gauge is sent
    public struct Emptied : IEvent
    {
        public int limit;
    }

    // A spark to make (Spark.cs), with the power it starts with
    public struct Kindled : IEvent
    {
        public int power;
    }

    // A placed object that makes gauges when told to, empties them all to fill again, and takes them all away
    // (Spawning.purr has the handlers, as the Launcher's has). Its Views are played once and handed what they read,
    // and the class has no plain code of its own: no frame goes through it, and the Views are played all the same,
    // for the events the game sends.
    public partial class Flood : SimulatedIdentity
    {
        public int made;

        [Command]
        public void Pour(int count, int limit, [Sender] PlayerID sender = default)
        {
            made += count;
            Match.Send(new Flooded { count = count, limit = limit });
            View(() => Dial.Splash(count));
        }

        [Command]
        public void Drain([Sender] PlayerID sender = default) => Match.Send(new Drained());

        [Command]
        public void Refill(int limit, [Sender] PlayerID sender = default) => Match.Send(new Refilled { limit = limit });

        [Command]
        public void Kindle(int power, [Sender] PlayerID sender = default) => Match.Send(new Kindled { power = power });

        // A pulse every so many ticks, with a View that is handed which pulse it is and the count the simulation
        // had as the View's line ran. No player's input decides a pulse, so a machine that predicts plays the
        // View ahead of the server's tick; what a command changes (the count, or whether there are pulses at all)
        // it learns of when the server says, after it has played. For two machines
        // (unity/tests/transports, ShownLinesTests.cs) and for one (ShownTests.cs).
        public int every;  // Ticks from one pulse to the next: 0 for none
        public int wait;   // ...and until the next one
        public int pulses;

        [Simulate]
        void Pulse()
        {
            if (every == 0) return;
            wait -= 1;
            if (wait > 0) return;
            wait = every;
            pulses += 1;
            View(() => Dial.Tally(pulses, made));
        }

        [Command]
        public void Pace(int ticks, [Sender] PlayerID sender = default)
        {
            every = ticks;
            wait = ticks;
        }

        [Command]
        public void Tally(int more, [Sender] PlayerID sender = default) => made += more;
    }
}
