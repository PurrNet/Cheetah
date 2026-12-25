// A [View] that moves an object that only shows: the Crate's Model, a child with no simulated class, Rigidbody or
// collider, which only this machine's code names. It is no entity, so Unity's runner never
// places it, and it moves with the Crate through Unity's hierarchy. The view shakes it for a while after this machine
// hears a knock; the Crate's own place stays the match's, and a view that moved it would be refused (PCS0553).
// The Views scene has one (Assets/Editor/ViewsSetup.cs), and Assets/Tests/Play/ViewsTests.cs
// knocks it.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Views
{
    public struct Planks
    {
        public int count;
        public List<int> lengths;
    }

    public class Crate : SimulatedIdentity
    {
        public int knocks;
        public Transform model;                                    // a child that only shows
        [Local] public float shake;

        [On<Damage>] void Knocked(Damage d) => knocks++;                   // simulation

        [On<Damage>, Local] void ShowKnock(Damage d) => shake = 0.5f;      // this machine, when it hears the knock

        [View]                                                     // this machine, every frame
        void Show()
        {
            shake = Mathf.Max(0, shake - Time.deltaTime);
            model.localPosition = new Vector3(Mathf.Sin(Time.time * 60) * shake * 0.1f, 0, 0);
        }

        // The frame's passes: a plain view writes, a native view after it reads that and
        // answers in the same frame, and a plain view after that one reads the answer, so `relayShown` is
        // `relayAsked * 10` at every frame's end, not a frame late
        [Local] public int relayAsked;
        [Local] public int relayPlanned;
        [Local] public int relayShown;

        [View] void RelayAsk() => relayAsked++;                                                  // plain pass 0
        [View, Native, After(nameof(RelayAsk))] void RelayPlan() => relayPlanned = relayAsked * 10;  // native pass 1
        [View, After(nameof(RelayPlan))] void RelayShow() => relayShown = relayPlanned;           // plain pass 1

        // What the server confirmed ([Verified]): the match's tick as this
        // machine predicts it and as the server confirmed it, which is never ahead
        [Local] public int tickPredicted;
        [Local] public int tickConfirmed;

        [View]
        void Ticks(in PurrNet.Cheetah.Builtins.Time time, [Verified] in PurrNet.Cheetah.Builtins.Time confirmed)
        {
            tickPredicted = time.tick;
            tickConfirmed = confirmed.tick;
        }

        // Long work on the game's worker threads: a [Worker] is the game's own, written
        // once, and started by its call from this machine's code. The Crate's view that waits saws its planks again
        // when its knocks changed, and isn't called while it waits; Assets/Tests/Play/WorkersTests.cs awaits both
        // workers from plain C# as well.
        [Local] public int sawnFor;    // 1 more than the knocks its planks were last sawn for: 0 before the first
        [Local] public int planks;     // Their lengths, summed
        [Local] public int saws;       // How often the view began

        [Worker]
        public static PurrTask<Planks> Saw(int knocks, List<int> grain)
        {
            var planks = new Planks { lengths = new List<int>() };
            foreach (int length in grain)
            {
                planks.lengths.Add(length * 2 + knocks);
                planks.count++;
            }
            return planks;
        }

        // One that may find nothing, given text and an array
        [Worker(WorkerPriority.Background)]
        public static PurrTask<int?> Knot(string grain, int[] rings)
        {
            for (int i = 0; i < rings.Length; i++)
                if (rings[i] == grain.Length) return i;
            return null;
        }

        [View]
        async PurrTask ShowPlanks()
        {
            if (sawnFor == knocks + 1) return;
            int from = knocks;
            saws++;
            var sawn = await Saw(from, new List<int> { 1, 2, 3 });
            planks = 0;
            foreach (int length in sawn.lengths) planks += length;
            sawnFor = from + 1;
        }

        // What the test knocks it with
        [Command]
        public void Knock(int amount, [Sender] PlayerID sender = default) => entity.Send(new Damage { amount = amount });
    }
}
