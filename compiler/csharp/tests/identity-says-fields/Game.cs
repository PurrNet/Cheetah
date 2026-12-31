using System;
using System.Text;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Texts that have the fields instead", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// Its words need what the simulation hasn't
public struct Clock
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");   // expect: PCS0946
}

// ...which another's own words are made with
public struct Lap
{
    public int number;
    public Clock time;
    public override string ToString() => $"lap {number} in {time}";
}

// ...and which only a HUD asks for
public struct Record
{
    public Late best;
    public string Board() => $"best {best}";
    public string Above() => Times.At(best);
}

public struct Late
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");
}

public static class Times
{
    public static string sign = "$";
    public static string Of(float seconds) => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");
    public static string At(Late late) => $"at {late}";
}

// Two whose words stop at the same place: each is said
public struct Split
{
    public float seconds;
    public override string ToString() => Times.Of(seconds);   // expect: PCS0946
}

public struct Best
{
    public float seconds;
    public override string ToString() => "best " + Times.Of(seconds);   // expect: PCS0946
}

// A static field that isn't the simulation's
public struct Price
{
    public int coins;
    public override string ToString() => Times.sign + coins;   // expect: PCS0946
}

// ...and one that all code shares
public struct Score
{
    static readonly StringBuilder text = new StringBuilder();
    public int points;

    public override string ToString()   // expect: PCS0946
    {
        text.Clear();
        text.Append(points).Append(" points");
        return text.ToString();
    }
}

// These two ask the match, which a property doesn't have to give, nor a list that's joined
public struct Aim
{
    public Runner target;
    public override string ToString() => $"-> {target.clock.seconds}";   // expect: PCS0946
}

public struct Order
{
    public Runner target;
    public override string ToString() => $"go to {target.clock.seconds}";   // expect: PCS0946
}

public struct Shop : IComponent
{
    public int coins;
    [Local] public int hover;
    public override string ToString() => $"{coins} coins, over {hover}";   // expect: PCS0946
}

// Its own words: it asks for no text of the Clock it names
public struct Round
{
    public float seconds;
    public override string ToString() => $"round of {new Clock { seconds = seconds }.seconds}";
}

public struct Struck : IEvent
{
    public int damage;
    public override string ToString() => $"hit for {damage}";   // expect: PCS0946
}

public struct Pad : IInput
{
    public float steer;
    public override string ToString() => $"steers {steer}";   // expect: PCS0946
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Runner());
        Spawn(new Teller());
        Spawn(new Dealer());
        Spawn(new Kiosk());
        Spawn(new Stall());
        Spawn(new Shop());
    }

    [Simulate]
    static void Sell(ref Shop shop)
    {
        shop.coins++;
        if (Match.tick == 2)
            Debug.Log($"{shop}");
    }

    [On<Struck>]
    static void Heard(Struck struck) => Debug.Log($"{struck}, {Words(struck)}");

    // What the warning says to write
    static string Words(Struck struck) => $"hit for {struck.damage}";
}
