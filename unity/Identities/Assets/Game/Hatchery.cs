// What a Unity developer drags and ticks in the Inspector, in the simulation: a prefab the code makes objects from,
// an object of the scene, and a [Flags] enum with several members ticked. Chick.cs and Beak.cs are what it makes: a
// prefab whose part names the prefab's root. The prefab and the scene are made by Assets/Editor/HatcherySetup.cs,
// through Unity's own API, and played by Assets/Tests/Play/HatcheryTests.cs, where plain C# reads it all back.

using System;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    [Flags]
    public enum Wards
    {
        None = 0,
        Fire = 1,
        Frost = 2,
        Storm = 4,
    }

    // Makes a chick of its prefab every ten ticks, three in all, each two steps further along x
    public class Hatchery : SimulatedIdentity
    {
        public Chick chickPrefab;   // A prefab, set in the Inspector: what Instantiate below is handed
        public Chick first;         // An object of the scene, set in the Inspector
        public Wards wards;         // Fire and Storm, ticked in the Inspector
        public Wards every;         // The Inspector's Everything, which Unity saves as -1
        public int hatched;
        public int ticks;
        public int storms;          // The ticks its wards had Storm
        public int frosts;          // ...and those they had Frost, which they get with the third chick

        [Simulate]
        void Hatch()
        {
            ticks += 1;
            if (wards.HasFlag(Wards.Storm)) storms += 1;
            if ((wards & Wards.Frost) != 0) frosts += 1;
            // The scene's own chick, through the reference: a hundred older on the fifth tick
            if (first != null && ticks == 5) first.age += 100;
            if (ticks % 10 != 0 || hatched >= 3) return;
            hatched += 1;
            var chick = Instantiate(chickPrefab, new Vector3(hatched * 2, 0, 5), Quaternion.identity);
            chick.number = hatched;
            chick.wards = wards & ~Wards.Fire | Wards.Frost;
            if (hatched == 3) wards |= Wards.Frost;
        }
    }
}
