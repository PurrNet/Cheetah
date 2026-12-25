using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Turns objects off and on as a Unity developer writes it (the Naps scene, made by Assets/Editor/NapsSetup.cs;
    // NapsTests.cs plays it). `gameObject.SetActive(false)` in tick `napAt`: from the end of that tick its [Simulate]
    // method isn't run, on every machine, and Unity's object is off. `sleeper` is an object the scene saved off: it is in
    // the match, off, with what it was saved with, until the Napper turns it on in tick `wakeAt`, through the reference.
    // `candle` is a script the scene saved disabled, which the Napper turns on in tick `lightAt` and off 60 later. Its OnDisabled counts
    // the times it was turned off.
    public class Napper : SimulatedIdentity
    {
        public int napAt;
        public int wakeAt;
        public int lightAt;
        public Napper sleeper;
        public Candle candle;
        public int ticks;
        public int disables;

        [Simulate]
        void Count()
        {
            ticks++;
            if (ticks == wakeAt) sleeper.gameObject.SetActive(true);
            if (candle != null && ticks == lightAt) candle.enabled = true; // The Sleeper has none
            if (candle != null && ticks == lightAt + 60) candle.enabled = false;
            if (ticks == napAt) gameObject.SetActive(false);
        }

        [On<Events.Disabled>]
        void OnDisabled(Events.Disabled e) => disables += 1;
    }
}
