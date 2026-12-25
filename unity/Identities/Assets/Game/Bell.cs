using System;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A C# event between simulated scripts, as a Unity developer writes one (the Bells scene, made by
    // Assets/Editor/BellsSetup.cs; BellsTests.cs plays it).
    // The Bell rings in each 30th tick: `Rang?.Invoke(rung)` calls the Ringer's `Heard`, which the Ringer's
    // [On] Awake subscribed, inside the tick, and is a shown line for the BellHud's `Show`, which plain C# subscribed in
    // its OnEnable.
    public partial class Bell : SimulatedIdentity
    {
        public int ticks;
        public int rung;
        public bool lastRing;
        public event Action<int> Rang;

        [Command]
        public void RingOnceMore([Sender] PlayerID sender = default) => lastRing = true;

        [Simulate]
        void Count()
        {
            ticks++;
            if (ticks % 30 == 0)
            {
                rung++;
                Rang?.Invoke(rung);
                if (lastRing) Match.Finish();
            }
        }

        // What the editor and a Development Build have, and a release player nothing of (DevTests.cs,
        // and unity/tests/players.mjs, which looks for the words in what each player holds)
        [Dev, Command] public void CheatRings(int count, [Sender] PlayerID sender = default)
        {
            rung = count;
            Debug.Log($"bell cheat: simulated {count}");
        }

        [Dev, Command, Local] string RingLabel() => "bell cheat: local " + rung;

        [Dev, View] void DrawRings()
        {
            if (BellCheats.Drawn != rung) BellCheats.Say("bell cheat: plain " + rung);
            BellCheats.Drawn = rung;
        }
    }

    [Dev] public static class BellCheats
    {
        public static int Drawn;
        public static string Said;
        public static void Say(string what) => Said = what;
    }
}
