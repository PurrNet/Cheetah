// The events a clip's Function can name: one with a float, an int and a string field
// at most each, and none else, can; the facts say which field takes which, or why one can't. And the scene: a
// fighter, a leaner and a poser, each with the match's animator.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Animator;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "PurrAnimator", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public struct HitboxOn : IEvent { public string bone; public float radius; }
public struct Footstep : IEvent { }
public struct Taunt : IEvent { public int times; public string line; public float pitch; }
public struct Aimed : IEvent { public Vector3 at; }
public struct Twice : IEvent { public float first; public float second; }

public static class Rules
{
    [View] static void Inspect(PurrAnimator animator) { }
    [Simulate] static void SetSpeed(Fighter mine, PurrAnimator animator) => animator.speed = mine.velocity;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        var fighter = Spawn(new Fighter(), new Animated(), new PurrNet.Cheetah.Builtins.Transform());
        Spawn(new Leaner(), new Animated());
        Spawn(new Poser(), new Animated());
        Spawn(new Aimer(), new Animated(), new PurrNet.Cheetah.Builtins.Transform());
        fighter.Send(new HitboxOn { bone = "RightHand", radius = 0.3f }); // As the bake sends a clip's event: to its entity
        Send(new Footstep());
        Send(new Taunt());
        Send(new Aimed());
        Send(new Twice());
    }

    [On<Footstep>] static void Stepped() { }
    [On<Taunt>] static void Taunted(Taunt t) { }
    [On<Aimed>] static void Aiming(Aimed a) { }
    [On<Twice>] static void Doubled(Twice t) { }
}
