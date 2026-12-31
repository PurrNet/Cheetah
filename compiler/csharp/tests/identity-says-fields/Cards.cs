using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Names that the struct keeps itself, which the simulation can't
public struct Card
{
    static readonly string[] Suits = { "clubs", "hearts" };
    public int suit;
    public override string ToString() => Suits[suit];   // expect: PCS0946
}

// ...nor a number that may be missing, nor text put together
public struct Suit
{
    static readonly int? Trump = 2;
    public int at;
    public override string ToString() => at == Trump ? "trump" : "plain";   // expect: PCS0946
}

public struct Pile
{
    static readonly string Name = $"{nameof(Pile)} of ";
    public int cards;
    public override string ToString() => Name + cards;   // expect: PCS0946
}

// ...nor a list that code changes, here by another name
public struct Trick
{
    static readonly int[] Taken = new int[2];
    public int by;

    public override string ToString()   // expect: PCS0946
    {
        var taken = Taken;
        taken[by]++;
        return $"trick {taken[by]}";
    }
}

// ...and a method that it keeps
public struct Chip
{
    static readonly Func<int, string> Format = worth => $"{worth} chips";
    public int worth;
    public override string ToString() => Format(worth);   // expect: PCS0946
}

// ...and a static class's list that a method makes
public struct Season
{
    public int at;
    public override string ToString() => Seasons.Names[at];   // expect: PCS0946
}

public static class Seasons
{
    public static readonly string[] Names = Make();
    static string[] Make() => new[] { "spring", "summer" };
}

// ...nor one with a key that a method makes
public struct Prize
{
    public int place;
    public override string ToString() => Prizes.Names[place];   // expect: PCS0946
}

public static class Prizes
{
    public static readonly Dictionary<int, string> Names = new Dictionary<int, string> { [First()] = "gold" };
    static int First() => 1;
}

// ...nor a value whose constructor works something out
public struct Badge
{
    static readonly Ribbon Plain = new Ribbon("plain", new Vector3(0, 0, 3));
    public int worn;
    public override string ToString() => $"{Plain.text}, worn {worn}";   // expect: PCS0946
}

public struct Ribbon
{
    public string text;
    public Vector3 hangs;
    public Ribbon(string text, Vector3 hangs) { this.text = text; this.hangs = hangs.normalized; }
}

// ...nor text with a `null` in it
public struct Slip
{
    static readonly Label None = new Label("none");
    public int worn;
    public override string ToString() => None.text + worn;   // expect: PCS0946
}

public struct Label
{
    public string text;
    public Label(string text) { this.text = text + null; }
}

// ...nor what only the engine makes
public struct Bow
{
    static readonly Line Up = new Line("up");
    public int at;
    public override string ToString() => Up.text + at;   // expect: PCS0946
}

public struct Line
{
    public string text;
    public Ray ray;
    public Line(string text) { this.text = text; ray = new Ray(Vector3.zero, Vector3.up); }
}

// ...nor a table with numbers that may be missing
public struct Room
{
    public int at;
    public override string ToString() => Rooms.All[at].name;   // expect: PCS0946
}

public static class Rooms
{
    public static readonly (string name, int? beds)[] All = { ("hall", null), ("loft", null) };
}

// ...also in a row's own list
public struct Attic
{
    public int at;
    public override string ToString() => Attics.All[at].name;   // expect: PCS0946
}

public struct Loft
{
    public string name;
    public List<int?> beds;
}

public static class Attics
{
    public static readonly Loft[] All = { new Loft { name = "north" } };
}

// Its own words: a part of what a constructor is handed is as plain, also of a `default`
public struct Hook
{
    static readonly Peg Left = new Peg("left", new Vector2(2, 3)), Right = new Peg("right", default);
    public int at;
    public override string ToString() => at == 0 ? $"{Left.text} at {Left.across}" : $"{Right.text} at {Right.across}";
}

public struct Peg
{
    public string text;
    public float across;
    public Peg(string text, Vector2 at) { this.text = text; across = at.x; }
}

// Its own words where code asks for them. What a field starts with is a constant, which can't run them
public struct Cost
{
    public int coins;
    public Cost(int coins) { this.coins = coins; }
    public override string ToString() => $"{coins} coins";
}

public struct Offer
{
    public string name, label, sign;
    public Cost cost;

    public Offer(string name, Cost cost)
    {
        this.name = name;
        this.cost = cost;
        label = name + " for " + cost;   // expect: PCS0946
        sign = cost.ToString();   // expect: PCS0946
    }
}

public static class Offers
{
    public static readonly Cost Low = new Cost(3);
    public static readonly string Sign = "From " + Low;   // expect: PCS0946
    public static readonly string[] Signs = { "Only " + Low, "Sold" };   // expect: PCS0946
    public static readonly Offer[] All = { new Offer("Hat", new Cost(4)) };
}

// Names in a static class are the match's to ask, which a property can't do, nor a method it calls
public static class Ranks
{
    public static readonly string[] Names = { "two", "three" };
}

public struct Rank
{
    public int at;
    public override string ToString() => Ranks.Names[at];   // expect: PCS0946
}

public struct Hand
{
    public const int Most = 5;
    public Rank best;
    public string Words() => $"holds {best}";
    public string Now => Words();
}

// Its own words: it asks for no text of the Hand it names, and reads nothing of the field whose name it says
public struct Deal
{
    public int cards;
    public override string ToString() => $"{cards} of {Hand.Most}, {nameof(Dealer.glow)}";
}

// Only a method that a property calls makes text of one
public struct Shift
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");   // expect: PCS0946
}

// Its hash is C#'s alone
public struct Seat
{
    public int number;
    public override int GetHashCode() => number * 7;
    public override string ToString() => $"seat {GetHashCode()}";   // expect: PCS0946
}

// Where the mouse is comes with the player's input, which a property isn't handed
public struct Sight
{
    public int shots;
    public override string ToString() => $"{shots} at {Input.mousePosition}";   // expect: PCS0946
}

// Asks another object, which a [Local] handler can't
public struct Note
{
    public Dealer from;
    public override string ToString() => $"from {from.dealt}";   // expect: PCS0946
}

// ...nor can what it calls
public struct Memo
{
    public Dealer from;
    public override string ToString() => $"memo from {from.dealt}";   // expect: PCS0946
}

// Its own words, also beside a Memo's or a Swing's: a [Local] method, and one that an event calls, can read a list of names
public struct Place
{
    public int at;
    public override string ToString() => Ranks.Names[at];
}

// Asks a player's keys, which nothing hands a method that an event calls
public struct Swing
{
    public int hits;
    public override string ToString() => Input.GetKey(KeyCode.A) ? "swings" : $"hit {hits}";   // expect: PCS0946
}

// ...and a frame has no time of its own there
public struct Stamp
{
    public float seconds;
    public override string ToString() => $"{seconds} and {Time.deltaTime}";   // expect: PCS0946
}

public struct Dealt : IEvent
{
    public Note note;
    public Memo memo;
    public Stamp stamp;
    public Place place;
    public Swing swing;
}

// Only a property calls the method that makes text of one, by the class that Kiosk derives from
public struct Fee
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");   // expect: PCS0946
}

// ...or reads the property that does
public struct Toll
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");   // expect: PCS0946
}

// ...or by an interface of it
public struct Ticket
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");   // expect: PCS0946
}

// ...or by one that only a class below the property's has
public struct Stub
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");   // expect: PCS0946
}

public static class Table
{
    public static string Since(Shift shift) => $"since {shift}";

    [On<Dealt>, Local]
    static void Heard(Dealt dealt) => Debug.Log($"{dealt.note}, {Read(dealt)}, {dealt.stamp}");

    static string Read(Dealt dealt) => $"{dealt.memo} {dealt.place}";
}
