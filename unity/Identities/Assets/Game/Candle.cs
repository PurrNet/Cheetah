using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A script the simulation turns on (the Naps scene, made by Assets/Editor/NapsSetup.cs; NapsTests.cs plays it):
    // saved disabled, so the match has it off, its [Simulate] method not run and its `Spawned` not heard, until the Napper
    // turns it on in tick `lightAt`, through a reference: `candle.enabled = true`.
    public class Candle : SimulatedIdentity
    {
        public int ticks, starts;
        [Local] public int viewed, updated; // This machine's: how often its [View] and its Update ran

        [On<Events.Spawned>]
        void OnSpawned(Events.Spawned e) => starts += 1;

        [Simulate]
        void Count() => ticks += 1;

        [View]
        void Flicker() => viewed += 1;

        void Update() => updated += 1;
    }
}
