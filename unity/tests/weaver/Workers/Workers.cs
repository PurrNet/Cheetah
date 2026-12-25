// [Worker] methods, and the plain C# that waits for them: a class's [View] and [On, Local], a static [View] run once
// a frame and one run for each entity. The post-processor writes a start into each worker (the running game's own
// worker, where it has it) and keeps each waiting view's task, so it isn't run again until it is done.
// Weaver.Workers.identities.json beside it is what the lowering would have written of it.

using System.Collections.Generic;
using PurrNet.Cheetah;

namespace Works
{
    public struct Load : IComponent
    {
        public int weight;
    }

    public struct Shift : ISingleton
    {
        public int number;
    }

    public struct Rang : IEvent
    {
        public int times;
    }

    public struct Order
    {
        public int size;
        public List<int> parts;
    }

    // What the methods did, for the tests: plain C# of no simulated class
    public static class Seen
    {
        public static int Ran, Fired, Cooled, Rung, Counted, Weighed;
        public static string Label;
    }

    public class Kiln : SimulatedIdentity
    {
        public int heat;
        [Local] public int built;

        // With a game running that has it, its call starts the game's worker; with none, this runs at the call
        [Worker]
        public static PurrTask<int> Bake(Order order, int heat)
        {
            Seen.Ran++;
            int sum = heat;
            foreach (int part in order.parts) sum += part;
            return sum * order.size;
        }

        [Worker(WorkerPriority.Background)]
        public static PurrTask<string> Label(string name, int? batch) => name + (batch ?? 0);

        // A [View] that waits: not run again for its entity until it is done
        [View]
        async PurrTask Fire()
        {
            Seen.Fired++;
            Seen.Cooled = built = await Bake(new Order { size = 2, parts = new List<int> { 1, 2 } }, heat);
        }

        // What only the game has: with no game to do the work, its own C# says so
        [Worker]
        public static PurrTask<float> Rounded(float x) => Halved(x);

        static float Halved(float x) => Math.Floor(x) / 2;

        // One that returns before it waits for anything makes no task: a [View] with nothing to do costs a call
        public static async PurrTask Idle(bool work)
        {
            if (work) await Bake(new Order { size = 1, parts = new List<int>() }, 1);
        }

        public static async PurrTask<int> Told(int given) => given > 0 ? given : await Bake(new Order { size = 1, parts = new List<int>() }, 1);

        // An [On<T>, Local] that waits: one for each event it hears
        [On<Rang>, Local]
        async PurrTask Ring(Rang rang)
        {
            Seen.Label = await Label("r", rang.times);
            Seen.Rung++;
        }
    }

    public static class Yard
    {
        // A static [View] that waits: one at a time
        [View]
        static async PurrTask Count(Shift shift)
        {
            Seen.Counted++;
            Seen.Counted += await Kiln.Bake(new Order { size = 1, parts = new List<int>() }, shift.number) * 100;
        }

        // ...and one for each entity, each waiting for its own
        [View]
        static async PurrTask Weigh(Load load, Entity entity)
        {
            Seen.Weighed++;
            Seen.Weighed += await Kiln.Bake(new Order { size = 1, parts = new List<int>() }, load.weight) * 100;
        }
    }
}
