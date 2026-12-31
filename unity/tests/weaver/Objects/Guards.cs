// Objects of the game's own classes that the match keeps, which plain C# is shown: a state of a class for each, an item
// alone, and those a list, an array, a queue, a stack, a grid or a struct has. The runtime makes and fills them, by what
// each field's C# type is; the woven code stores what it is handed.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Objects
{
    public abstract class Mood
    {
        public int since;
        int hidden;
        public virtual string Says() => "?" + hidden;
    }

    public class Calm : Mood
    {
        public override string Says() => "calm";
    }

    public class Angry : Mood
    {
        public int level;
        public Item with;
        public Bell at;          // A simulated class, which only this class of the family names
        public System.Action done; // Which method the match keeps: an object has none here

        public Angry(int level)
        {
            this.level = level;
        }

        public override string Says() => "angry";
    }

    public class Item
    {
        public int count;
        public List<int> marks = new List<int>();

        public Item(int count)
        {
            this.count = count;
        }
    }

    public struct Pocket
    {
        public Item item;
        public int size;
    }

    public class Unheld // No field of the match's has one
    {
        public int nothing;
    }

    public class Bell : SimulatedIdentity
    {
        public int rung;
    }

    public class Guard : SimulatedIdentity
    {
        public static readonly Item Spare = new Item(7);

        public Mood mood = new Calm();
        public Item item = Spare;
        public Pocket pocket;
        public List<Item> bag = new List<Item>();
        public Item[] slots = new Item[2];
        public Queue<int> line = new Queue<int>();
        public Stack<Item> pile = new Stack<Item>();
        public int[,] grid = new int[2, 3];
        public Dictionary<int, Item> byName = new Dictionary<int, Item>();
        public System.Action done;
        public string text;

        [OnChanged(nameof(mood)), Local]
        void Felt(Mood was, Mood now)
        {
            text = (was == null ? "none" : was.Says()) + " to " + (now == null ? "none" : now.Says());
        }

        // Plain C#: a HUD reads them all
        void Update()
        {
            text = mood is Angry angry ? "angry " + angry.level : "calm";
            text += item.count + pocket.item.count + bag.Count + slots.Length + line.Count + pile.Count + grid.Length + byName.Count;
            if (done != null) text = null; // ...but which method the match keeps
        }
    }
}
