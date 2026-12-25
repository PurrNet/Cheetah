using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;

public class Health : SimulatedIdentity
{
    public int value = 100;

    // system Health_Recover(mut Health health, without Poisoned)
    [Simulate]
    void Recover()
    {
        if (HasComponent<Poisoned>()) return;
        value = Math.Min(value + 1, 100);
    }
}

public static partial class Entities
{
    [View, Native]
    static void Ground(ref Pointing pointing)
    {
        if (pointing.down && !pointing.onBall) PurrCommands.Drop(pointing.world);
        pointing.status = $"{pointing.balls} entities, {pointing.poisoned} with Poisoned";
    }
}
