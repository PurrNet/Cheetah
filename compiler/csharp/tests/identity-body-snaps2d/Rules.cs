using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "2D bodies snapped where they are put")]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Rig(), new Body(), new Box());
    }
}
