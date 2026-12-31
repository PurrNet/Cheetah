using System;
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // An object the match keeps for an Ogre. It has a private field, a property that reads it, and no constructor that takes
    // nothing: what plain C# is shown is made without one, and filled with the match's values.
    public class Loot
    {
        public int worth;
        int polished;

        public int Shine => worth + polished;

        public Loot(int worth)
        {
            this.worth = worth;
        }

        public void Polish() => polished += 1;
    }

    // One Unity saves with the scene
    [Serializable]
    public class Perk
    {
        public int rank;
    }

    // A class in a class, a list of them and a text
    public class Den
    {
        public string name;
        public Loot best;
        public List<Loot> kept = new List<Loot>();

        public Den(string name)
        {
            this.name = name;
        }
    }

    public struct Pouch
    {
        public int count;
        public Loot loot;
    }

    // What an Ogre feels: a class for each state, two of them written inside the Ogre. What the base keeps to itself is the
    // state's too
    public abstract class Temper
    {
        int rises;

        public int Since { get; protected set; }
        public int Rises => rises;
        public abstract string Says();
        protected void Count() => rises += 1;
    }

    // Objects of the game's own classes that the match keeps, alone and in each collection (the Ogres scene, made by
    // Assets/Editor/OgresSetup.cs; OgresTests.cs plays it). Its commands change them, and plain C# reads them all: the
    // OgreHud, a Local handler of a change, a handler of an event, and the tests.
    public partial class Ogre : SimulatedIdentity
    {
        public class Calm : Temper
        {
            public override string Says() => "calm";
        }

        public class Angry : Temper
        {
            public int Level { get; private set; }
            public Loot wants;
            public Ogre at;

            public Angry(int since, int level, Ogre at)
            {
                Since = since;
                Level = level;
                wants = new Loot(level * 10);
                this.at = at;
            }

            public void Rise()
            {
                Level += 1;
                Count();
            }

            public override string Says() => "angry";
        }

        public int ticks;
        [NonSerialized] public Temper temper = new Calm();
        [NonSerialized] public Loot held = new Loot(1); // Polished in each tick
        public Perk perk = new Perk();
        [NonSerialized] public Pouch pouch;
        [NonSerialized] public Den den = new Den("cave");
        [NonSerialized] public List<Loot> hoard = new List<Loot>();
        [NonSerialized] public Loot[] worn = new Loot[2];
        [NonSerialized] public Dictionary<int, Loot> shelf = new Dictionary<int, Loot>();
        [NonSerialized] public Queue<Loot> line = new Queue<Loot>();
        [NonSerialized] public Stack<Loot> pile = new Stack<Loot>();
        [NonSerialized] public int[,] map = new int[2, 3];
        [NonSerialized] public Ray[] looks = new Ray[1];

        public event Action<Loot> Found;

        [Local] public int turns;     // This machine's: how often it heard the temper change
        [Local] public string turned; // ...and from what to what

        [Simulate]
        void Think()
        {
            ticks += 1;
            held.Polish();
        }

        [Command]
        public void Provoke(int level, [Sender] PlayerID sender = default)
        {
            if (temper is Angry) ((Angry)temper).Rise();
            else temper = new Angry(ticks, level, this);
        }

        [Command]
        public void Soothe([Sender] PlayerID sender = default) => temper = new Calm();

        [Command]
        public void Forget([Sender] PlayerID sender = default) => temper = null;

        [Command]
        public void Take(int worth, [Sender] PlayerID sender = default)
        {
            held = new Loot(worth);
            perk.rank += 1;
            pouch.count += 1;
            pouch.loot = new Loot(worth + 1);
            den.best = new Loot(worth + 2);
            den.kept.Add(new Loot(worth + 3));
            hoard.Add(new Loot(worth + 4));
            worn[1] = new Loot(worth + 5);
            shelf[worth] = new Loot(worth + 6);
            line.Enqueue(new Loot(worth + 7));
            pile.Push(new Loot(worth + 8));
            map[1, 2] = worth;
            looks[0] = new Ray(new Vector3(worth, 0, 0), Vector3.up);
            Found?.Invoke(new Loot(worth + 9));
        }

        [Command]
        public void Drop([Sender] PlayerID sender = default)
        {
            hoard.RemoveAt(0);
            line.Dequeue();
            pile.Pop();
        }

        [OnChanged(nameof(temper)), Local]
        void Felt(Temper was, Temper now)
        {
            turns += 1;
            turned = Said(was) + " to " + Said(now);
        }

        static string Said(Temper temper) => temper == null ? "nothing" : temper is Angry angry ? "angry " + angry.Level : temper.Says();
    }
}
