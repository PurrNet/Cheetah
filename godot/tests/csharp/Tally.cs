using System.Collections.Generic;
using PurrNet.Cheetah;

// Copied into DemoCSharp by the live C# tests alone.
public enum BuildKind : byte { None, Mill, Tower }
public struct BuildOrder
{
    public BuildKind Kind;
    public int Quantity { get; set; }
}

public struct Tallied : IEvent
{
    public PlayerID Sender;
    public int Count, Total, Digits;
}

public struct TallyBroadcast : IEvent
{
    public int Count;
}

public partial class Arena
{
    [Local] public int ContactTrace;
    public int GetContactTrace() => ContactTrace;

    [On<Events.Touched2D>, Local]
    void ShowTouch(Events.Touched2D e) => ContactTrace = ContactTrace * 10 + (e.Other != null && e.Trigger ? 1 : 0);

    [On<Events.Touched2D>, Local, Verified]
    void ConfirmTouch(Events.Touched2D e) => ContactTrace = ContactTrace * 10 + (e.Other != null && e.Trigger ? 2 : 0);

    [On<Events.Parted2D>, Local]
    void ShowExit(Events.Parted2D e) => ContactTrace = ContactTrace * 10 + (e.Other != null && !e.Trigger ? 3 : 0);

    [On<Events.Touched>, Local]
    void ShowTouch3D(Events.Touched e) => ContactTrace = ContactTrace * 10 + (e.Other != null && e.Trigger ? 4 : 0);

    [On<Events.Parted>, Local, Verified]
    void ConfirmExit3D(Events.Parted e) => ContactTrace = ContactTrace * 10 + (e.Other != null && !e.Trigger ? 5 : 0);

    // The player node of whoever sends it
    public int Praised;
    [Command]
    public void Praise(int points, [Sender] Player by = null)
    {
        if (by == null) return;
        by.Score += points;
        Praised++;
    }

    public int ConsolePoints;
    [Dev, Command, Local] string SetFov(float degrees) => "local " + degrees;
    [Dev, Command, Local] static string Describe(BuildKind kind) => kind.ToString();
    [Dev, Command]
    public void GivePoints(int amount, [Sender] PlayerID sender = default) => ConsolePoints += amount;
    public int GetConsolePoints() => ConsolePoints;

    public int OrderBatches, OrderCount, OrderTrace;
    public PlayerID OrderedBy;

    // The static handler runs in native local code. Both plain C# and an instance view must see its writes.
    [Local] public static int VerifiedTallies;
    [Local] public int TalliesShown;

    [On<TallyBroadcast>, Local, Verified]
    static void CountTallies(TallyBroadcast result) => VerifiedTallies = VerifiedTallies * 10 + result.Count + 1;

    [View]
    void ShowTallies() => TalliesShown = VerifiedTallies;

    [On<Tallied>, Local, Verified]
    void OnTallied(Tallied result)
    {
        Tally.Reports += $"{result.Sender.Id}/{result.Count}/{result.Total}/{result.Digits} ";
    }

    [Command]
    public void ClaimOrders([Sender] PlayerID sender = default) => GiveOwnership(sender);

    [Command, WithOwnership]
    public void QueueOrders(BuildOrder first, List<BuildOrder> rest, [Sender] PlayerID sender = default)
    {
        OrderBatches += 1;
        OrderedBy = sender;
        OrderCount = rest.Count;
        OrderTrace = (int)first.Kind * 10 + first.Quantity;
        foreach (var order in rest)
            OrderTrace = OrderTrace * 100 + (int)order.Kind * 10 + order.Quantity;

        // In the two-player test the host takes over before the client tries again.
        foreach (var body in FindAll<Player>())
            if (body.OwnerId != sender)
                GiveOwnership(body.OwnerId);
    }
}

public static partial class Tally
{
    public static string Reports = "";

    [Command]
    public static void Single(int value, [Sender] PlayerID sender = default) => Report(sender, 1, value, value);

    [Command]
    public static void Sum(List<int> values, [Sender] PlayerID sender = default)
    {
        int total = 0, digits = 0;
        foreach (var value in values)
        {
            total += value;
            digits = digits * 10 + value;
        }
        Report(sender, values.Count, total, digits);
    }

    static void Report(PlayerID sender, int count, int total, int digits)
    {
        Match.Send(new TallyBroadcast { Count = count });
        foreach (var arena in Match.FindAll<Arena>())
            arena.Send(new Tallied { Sender = sender, Count = count, Total = total, Digits = digits });
    }
}
