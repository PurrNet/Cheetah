using System.Collections.Generic;
using UnityEngine;

namespace Shown
{
    // What a Gauge's lines and a Spark's reach: plain C# on the same object, which keeps what it was told
    public class Dial : MonoBehaviour
    {
        public float charge;
        public int limit, sets, rings, rang;

        // Of every dial, for the measures: counted here, where no frame is charged for the counting
        public static int Sets, Rings;

        // What a Flood's one shown line calls (Flood.cs): how often, and the count it was handed last
        public static int Splashes, Splashed;

        public static void Splash(int count)
        {
            Splashes++;
            Splashed = count;
        }

        // What a Flood's pulse tells (Flood.cs): which pulse and the count it was handed, in the order told, and
        // when by the machine's clock (which two editors on one machine share)
        public struct Tallied
        {
            public int pulse, made;
            public long at; // DateTime.UtcNow.Ticks
        }

        public static readonly List<Tallied> Tallies = new List<Tallied>(256);

        public static void Tally(int pulse, int made)
        {
            Tallies.Add(new Tallied { pulse = pulse, made = made, at = System.DateTime.UtcNow.Ticks });
        }

        // What a Health's fuse tells (Health.cs), as it is lit (`burnt` 0) and when its wait ends (which of the
        // fuses burnt it is): the health and the tick's time it was handed, and in which of Unity's frames
        public struct Fused
        {
            public int fuse, burnt, health, frame;
            public float time;
        }

        public static readonly List<Fused> Fuses = new List<Fused>(16);

        public static void Fuse(int fuse, int burnt, int health, float time)
        {
            Fuses.Add(new Fused { fuse = fuse, burnt = burnt, health = health, frame = Time.frameCount, time = time });
        }

        // A Gauge's dial listens to the C# event its gauge raises (Gauge.cs), as plain C# listens to one, from the
        // object's first frame; the runner keeps the object for its next entity, and the listener with it
        void Awake()
        {
            if (GetComponent(typeof(Gauge)) is Gauge gauge)
                gauge.Leveled += SetLevel;
        }

        public void SetLevel(float charge, int limit)
        {
            this.charge = charge;
            this.limit = limit;
            sets++;
            Sets++;
        }

        public void Ring(int level)
        {
            rang = level;
            rings++;
            Rings++;
        }

        // What a Spark's Awake tells it (Spark.cs): how often, with what, and in which of Unity's frames
        public int woke, wokeWith, wokeFrame;
        public static int Woken;

        public void Woke(int power)
        {
            woke++;
            wokeWith = power;
            wokeFrame = Time.frameCount;
            Woken++;
        }
    }
}
