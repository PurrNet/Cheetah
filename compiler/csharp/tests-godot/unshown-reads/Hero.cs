using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "Unshown", tickRate = 60)]

public struct Main : IScene { }

public enum MoodKind { Calm, Angry }

public class Bag { public int Gold; }

public abstract class Mood { public float Since; }
public class Calm : Mood { }
public class Angry : Mood { public int Heat; }

public struct Pack { public int Count; public Queue<int> Next; }

public struct Paid : IEvent { public int Count; public Bag Bag; public Pack Pack; }

// What the match keeps and Godot's plain code can't be shown: classes of the game's own, queues, stacks and grids
public partial class Hero : SimulatedIdentity
{
    public Bag Bag = new();
    public List<Bag> Bags = new();
    public Dictionary<int, Bag> Banks = new();
    public Queue<int> Orders = new();
    public Stack<Bag> Pile = new();
    public int[,] Map = new int[2, 3];
    public Pack Pack;
    public Mood Mood;
    public MoodKind Kind;
    public Bag Purse = new();
    public Bag Chest = new();
    public int Spent;
    public List<int> Scores = new();
    public int[][] Rows = new int[2][];
    public Bag Unread = new();

    // Simulated code runs these, and a HUD may ask them too
    public int Coins => Purse.Gold;
    public int Rich() => Chest.Gold + Coins;

    [Simulate]
    void Tick()
    {
        Bag.Gold += 1;
        Unread.Gold += 1;
        Bags.Add(new Bag { Gold = 2 });
        Banks[1] = new Bag { Gold = 3 };
        Orders.Enqueue(Orders.Count);
        Pile.Push(new Bag());
        Map[1, 2] += 1;
        Pack.Count += 1;
        Mood = new Angry { Heat = 1 };
        Kind = MoodKind.Angry;
        Purse.Gold += 1;
        Chest.Gold += Coins;
        Spent = Rich();
        Scores.Add(1);
        Rows[0] = new int[2];
        this.Send(new Paid { Count = 1, Bag = new Bag { Gold = 1 } });
    }

    [Export] public Label Sign;

    [View]
    void Show() => Sign.Text = $"{Orders.Count} {nameof(Unread)}"; // expect: PCS0601

    [OnChanged(nameof(Mood)), Local]
    void Turned(Mood was, Mood now) => Sign.Text = now?.Since.ToString(); // expect: PCS0601

    [OnChanged(nameof(Bag)), Local]
    void Counted(Bag now) => Sign.Text = now?.Gold.ToString(); // expect: PCS0601

    // Told only that it changed, which works
    [OnChanged(nameof(Mood)), Local]
    void Felt() => Sign.Text = Kind.ToString();

    [On<Paid>, Local]
    void Hear(Paid paid)
    {
        Sign.Text = paid.Count.ToString();
        Sign.Text += paid.Bag?.Gold; // expect: PCS0601
        Sign.Text += paid.Pack.Count;
        Sign.Text += paid.Pack.Next?.Count; // expect: PCS0601
    }
}
