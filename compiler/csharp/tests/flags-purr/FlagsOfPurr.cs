// An enum the game's own Purr declares `flags` (sides.purr) is worked on from C# as a [Flags] enum of the C#'s is:
// purrc writes its C# with [Flags], and the operators, HasFlag, C#'s 0 and the casts are written as for any other.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Flags of Purr", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class FlagsOfPurr
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Fence { open = Sides.Left | Sides.Top });

    [Simulate]
    static void Opens(ref Fence fence)
    {
        if (fence.open.HasFlag(Sides.Left)) fence.count++;
        if ((fence.open & Sides.Right) == 0) fence.open |= Sides.Right;
        fence.open &= ~Sides.Top;
        if (fence.open == 0) fence.open = (Sides)3;
        fence.count += (int)(fence.open ^ Sides.Left);
    }
}
