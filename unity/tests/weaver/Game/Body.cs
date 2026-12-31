// The fixture's class with every kind of field: what plain C# reads of the simulation's (Update, below), what it
// doesn't, what is this machine's (which the simulation's own code reads, writes, or neither), what is Unity's, and
// what plain C# isn't shown yet.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;

namespace Fixture
{
    public enum Mood : byte { Calm, Angry, Asleep }

    public enum Team { Red, Blue, Green }

    public struct Custom
    {
        public int a;
        public float b;
    }

    // A struct of the game's own with every kind of value in it, one of them another struct
    public struct Deep
    {
        public Custom inner;
        public Mood mood;
        public string title;
        public Vector3 at;
        public Launcher aim;
        public List<float> weights;
    }

    // ...and one that holds what plain C# isn't shown
    public struct Odd
    {
        public int fine;
        public System.Action lookup;
    }

    public class Body : SimulatedIdentity
    {
        public float mass = 1;
        public Vector3 velocity;
        public float3 spin;
        public int hits;
        public bool awake;
        public Team team;
        public Mood mood;
        public string label;
        public new Entity owner;
        public long big;
        public double precise;
        public Quaternion facing;
        public float unread = 7;                // The simulation's, which no plain code reads
        public int Score { get; private set; }  // A property is a field too
        public List<int> history;               // A list, filled where it is
        public Custom custom;                   // A struct of the game's own: each of its fields
        public Launcher partner;                // A reference to another entity by its class: that class on its GameObject
        public Deep deep;
        public List<Team> teams;                // Lists of the other kinds of values
        public List<Launcher> partners;
        public List<Vector3> path;
        public List<System.Action> names;       // Not shown in plain C#: which methods the match keeps
        public List<Custom> customs;            // ...a list of structs
        public Odd odd;                         // ...and a struct that holds what isn't
        public string aims = "Enemy";           // ...and text the code reads as a tag, which the match keeps as a number
        [Local] public float seen;              // This machine's: the simulation's own code reads and writes it
        [Local] public Entity who;              // ...only reads it
        [Local] public int counted;             // ...does neither: plain C#'s own
        [Local] public Mood feeling;
        [Local] public string note;
        [Local] public Launcher aimedAt;
        [Local] public Custom tuned;
        [Local] public List<int> picked;        // A list is shown, and not sent
        [Local] int glow;                       // Behind a property, whose setter is where it is written
        public int Glow { get => glow; set => glow = value; }
        [Local] public float drawn;             // The simulation's own code only writes it
        public ParticleSystem sparks;           // Unity's

        // What the simulation runs: lowered, never run as C#. What it reads is no plain code's reading.
        [Simulate]
        void Step()
        {
            hits += 1;
            unread += mass;
        }

        // Plain C#: every field read here is one the fill stores
        void Update()
        {
            seen = mass + velocity.x + spin.y + hits + (awake ? 1 : 0) + (int)team + (int)mood + (label != null ? label.Length : 0) + big + (float)precise + Score + facing.w;
            who = owner;
        }

        // The editor's own, which runs with no match: its reading counts for nothing
        void OnValidate()
        {
            if (unread < 0) unread = 0;
        }

        // Plain C# reading a list, a struct of the game's own and a reference, and writing a [Local] field nothing
        // the simulation runs reads: left as written
        void LateUpdate()
        {
            counted = (history != null ? history.Count : 0) + custom.a + (partner != null ? 1 : 0);
        }

        // ...every other kind of value plain C# is shown
        public float Sum()
        {
            float sum = deep.inner.b + (int)deep.mood + (deep.title != null ? deep.title.Length : 0) + deep.at.z + (deep.aim != null ? 1 : 0);
            if (deep.weights != null) foreach (var weight in deep.weights) sum += weight;
            if (teams != null) foreach (var team in teams) sum += (int)team;
            if (partners != null) foreach (var one in partners) sum += one != null ? 1 : 0;
            if (path != null) foreach (var point in path) sum += point.y;
            return sum + seen + drawn + (note != null ? note.Length : 0) + (picked != null ? picked.Count : 0);
        }

        // Plain C# reading what it isn't shown yet: said, where it is read
        public int Lacking()
        {
            return (names != null ? names.Count : 0) + (customs != null ? customs.Count : 0) + odd.fine + aims.Length;
        }

        // Plain C# writing this machine's fields the simulation's own code reads: each is sent. A struct's field
        // written is the struct written; a look at one writes nothing.
        public void Aim(Launcher at, string why)
        {
            feeling = at != null ? Mood.Angry : Mood.Calm;
            note = why;
            aimedAt = at;
            tuned.a = 5;
            Glow = tuned.a + (int)tuned.b;
            if (tuned.ToString() == null) counted = -1;
        }

        public void Tune(Custom to) => tuned = to;

        // ...and one a write can't pass yet: said, where it is written
        public void Pick(List<int> which) => picked = which;

        // One the simulation's own code writes and never reads: lost, said once, where it is first written
        public void Draw(float to) => drawn = to;

        public void Redraw() => drawn += 1;

        // A worker's result, written once it is back: the write is in the class the compiler makes of the async method
        [Worker] static PurrTask<string> Weigh(int times) => new string('=', times);
        public async PurrTask Settle(int times) => note = await Weigh(times);

        // What plain C# isn't shown, read only by helpers the simulation's coroutine and async method call (the trial's
        // bomber): their steps run in the simulation, so nothing is said of it
        public Dictionary<int, int> cells;

        [On<Events.Spawned>]
        async PurrTask Later()
        {
            await Wait.Seconds(0.5f);
            Forget();
        }

        void Forget() => cells.Clear();

        [On<Events.Spawned>]
        void Begin() => StartCoroutine(Steps());

        System.Collections.IEnumerator Steps()
        {
            yield return null;
            Count();
        }

        int Count() => cells.Count;
    }
}
