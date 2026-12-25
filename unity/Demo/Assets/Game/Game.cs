// The arena's settings and its events. Every script here is written as the surface page's "Works" column spells it:
// a simulated class is a MonoBehaviour that derives from SimulatedIdentity.

using PurrNet.Cheetah;

[assembly: Settings(title = "Arena", maxPlayers = 4)]

// A bullet met something that can be hurt: `from` is who fired it
public struct Damage : IEvent
{
    public int amount;
    public Entity from;
}

// What a player's bullet took down: a point for the player who fired it
public struct Scored : IEvent
{
    public int points;
}
