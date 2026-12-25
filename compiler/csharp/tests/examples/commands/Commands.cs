// Commands: what a player asks of the match, which checks who asked. Written in C#. Its names' defaults are text,
// which needs C# 10's field initializers (csc.rsp): [Default] takes numbers only.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Commands", tickRate = 30, maxPlayers = 4)]

public struct Main : IScene { }

public struct Badge : IComponent
{
    public string name = "Player";
    public int seat;

    // This machine's own, for the engine the game runs in: where the badge sits, what it says, whether it's this
    // player's, and the button under it, which the engine sets when it's pressed.
    [Local] public float2 place;
    [Local] public string label;
    [Local] public bool mine;
    [Local] public bool pressed;

    public Badge() { }
}

public struct Roster : ISingleton
{
    public Dictionary<PlayerID, Entity> badges;
    public int arrivals;
    public int refused;
}

public static partial class Commands
{
    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined, ref Roster roster)
    {
        roster.badges[joined.player] = Spawn(new Badge { seat = roster.arrivals % 2 }, new Owner { player = joined.player });
        roster.arrivals += 1;
    }

    [On<Events.PlayerLeft>]
    static void Depart(Events.PlayerLeft left, ref Roster roster)
    {
        roster.badges[left.player].Destroy(); // expect: PCS0918 PCS0938
        roster.badges.Remove(left.player);
    }

    // An action a player submits. A call passes what the player says, never who
    // they are: `sender` comes from the player's connection. The badge is the one
    // the command was called for, and being called for a badge isn't permission to
    // change it.
    [Command]
    static void Rename(string name, in Owner owner, ref Badge badge, ref Roster roster, [Sender] PlayerID sender)
    {
        if (sender != owner.player)
        {
            roster.refused += 1;
            return;
        }
        if (name.Length == 0 || name.Length > 12) return;
        badge.name = name;
    }
}

// What's typed stays on this machine until a command takes it to the match.
[Local]
public struct Draft : ISingleton
{
    public string name = "Ada"; // The engine's text field writes it
    public string refused;      // A line the engine shows

    public Draft() { }
}

public static partial class Commands
{
    // The play area's width, which the seats are spread across.
    public const float WIDTH = 640;

    static float2 Seat(int seat)
    {
        return new float2(WIDTH * (0.27f + seat * 0.46f), 190);
    }

    [View, Native]
    static void Backdrop(in Roster roster, ref Draft draft)
    {
        draft.refused = $"Commands the match refused: {roster.refused}";
    }

    [View, Native, WithOwnership]
    static void Mine(ref Badge badge, in Draft draft)
    {
        badge.place = Seat(badge.seat);
        badge.label = $"{badge.name}, yours";
        badge.mine = true;
        if (badge.pressed)
        {
            badge.pressed = false;
            PurrCommands.Rename(draft.name);
        }
    }

    [View, Native, WithoutOwnership]
    static void Theirs(ref Badge badge)
    {
        badge.place = Seat(badge.seat);
        badge.label = badge.name;
        badge.mine = false;
        // Nothing stops a machine from calling this. The command's code refuses it.
        if (badge.pressed)
        {
            badge.pressed = false;
            PurrCommands.Rename("Mine now");
        }
    }
}
