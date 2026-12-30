using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public class Shot : SimulatedIdentity
{
    public float power;
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Shooter(), new Body(), new PurrNet.Cheetah.Builtins.Transform());
}
