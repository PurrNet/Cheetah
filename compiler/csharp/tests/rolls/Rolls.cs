// Rolls: in Purr code, Unity's static Random is Purr's rolls (a generator of the run's own, the same on every
// machine); a Purr Random value is a sequence of the game's.

using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using URandom = UnityEngine.Random;

public struct Die : IComponent
{
    public int face;
    public float spin;
    public float3 axis;
    public PurrNet.Cheetah.Builtins.Random sequence;
}

public struct Main : IScene { }

public static class Dice
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Die { sequence = new PurrNet.Cheetah.Builtins.Random(7) });

    [Simulate]
    static void Roll(ref Die die)
    {
        die.face = URandom.Range(1, 7);
        die.spin = URandom.Range(0f, 360f) + URandom.value;
        die.axis = URandom.onUnitSphere;
        die.face += die.sequence.NextInt(2);
    }
}
