using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;

public class Ball : SimulatedIdentity
{
    public float2 position;
    public float radius = 0.3f;
    [Local] public float size; // How big its health makes it on this machine, and its color
    [Local] public Color shade;

    // command() Ball_Poison(PlayerID sender, with Ball): AddComponent waits for the end of the tick, as Add does
    [Command]
    void Poison([Sender] PlayerID sender = default) => AddComponent<Poisoned>();

    // RemoveComponent, and Unity's own way of saying it
    [Command]
    void Cure([Sender] PlayerID sender = default) => Destroy(GetComponent<Poisoned>());

    // A view that writes this machine's singleton is the simulation's local code, a static method: a class's own
    // [View] is plain C# on its object, which reads the simulation and changes nothing of it.
    // view Ball_Healthy(mut Ball ball, Health health, mut Pointing pointing, without Poisoned)
    [View, Native, Without<Poisoned>]
    static void Healthy(Ball ball, Health health, ref Pointing pointing)
    {
        ball.size = ball.radius * (0.4f + health.value * 0.006f);
        ball.shade = new Color(0.98f, 0.75f, 0.14f);
        pointing.balls += 1;
        if (Math.Distance(pointing.world, ball.position) > ball.radius) return;
        pointing.onBall = true;
        if (pointing.down) ball.Poison();
    }

    // view Ball_Sick(mut Ball ball, Health health, mut Pointing pointing, with Poisoned)
    [View, Native, With<Poisoned>]
    static void Sick(Ball ball, Health health, ref Pointing pointing)
    {
        ball.size = ball.radius * (0.4f + health.value * 0.006f);
        ball.shade = new Color(0.18f, 0.83f, 0.75f);
        pointing.balls += 1;
        pointing.poisoned += 1;
        if (Math.Distance(pointing.world, ball.position) > ball.radius) return;
        pointing.onBall = true;
        if (pointing.down) ball.Cure();
    }
}
