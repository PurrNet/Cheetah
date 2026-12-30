// Plain C# that holds an object of the match's in a local and changes it: the match never hears of it, so each is refused
// as a write of the field itself is. What it reads of them is fine, and so is what is its own.

using System.Collections.Generic;
using PurrNet.Cheetah;

public abstract class Mood
{
    public int since;

    public void Age() => since++;
    public int Years() => since / 60;
}

public class Calm : Mood { }

public class Angry : Mood
{
    public int level;
    public Item with = new Item();
}

public class Item
{
    public int count;
    public List<int> marks = new List<int>();
}

public struct Slot
{
    public Item item;
    public int size;
}

public class Coin
{
    public int worth;
}

public class Guard : SimulatedIdentity
{
    public int hp;
    public Mood mood = new Calm();
    public Item item = new Item();
    public Slot slot;
    public Guard friend;
    public List<Item> bag = new List<Item>();
    public Dictionary<string, Item> named = new Dictionary<string, Item>();
    public Queue<Item> line = new Queue<Item>();
    public Coin coin = new Coin();
    [Local] public Item own = new Item();

    [Simulate]
    void Step()
    {
        mood.Age();
        if (mood.since > 5) mood = new Angry { level = 3 };
        item.count++;
        bag.Add(new Item());
        named["a"] = new Item();
        line.Enqueue(new Item());
        slot.size++;
        slot.item = new Item();
        coin.worth++;
        hp--;
    }

    void LateUpdate()
    {
        if (mood is Angry angry) angry.level = 9; // expect: PCS0506
    }

    [View]
    void Show()
    {
        var held = item;
        held.count = 4; // expect: PCS0506
        if (mood is Calm calm) calm.Age(); // expect: PCS0506
    }

    [OnChanged(nameof(coin)), Local]
    void Paid(Coin was, Coin now)
    {
        now.worth = was.worth; // expect: PCS0506
    }
}
