using System;
using PurrNet.Cheetah;
using UnityEngine;

// Names that the struct keeps itself, which the simulation can't
public struct Card
{
    static readonly string[] Suits = { "clubs", "hearts" };
    public int suit;
    public override string ToString() => Suits[suit];   // expect: PCS0946
}

// ...and a method that it keeps
public struct Chip
{
    static readonly Func<int, string> Format = worth => $"{worth} chips";
    public int worth;
    public override string ToString() => Format(worth);   // expect: PCS0946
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

public struct Dealt : IEvent
{
    public Note note;
}

public static class Table
{
    public static string Since(Shift shift) => $"since {shift}";

    [On<Dealt>, Local]
    static void Heard(Dealt dealt) => Debug.Log($"{dealt.note}");
}
