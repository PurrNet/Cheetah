// A character whose model is a child, with the PurrAnimator, and whose script is on the root: run by
// compiler/tests/e2e/identity_kept_animators_test.c, whose Purr (identity_kept_animators.purr) gives the model a
// humanoid's controller, and the root its place.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Animator;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A PurrAnimator on a child", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        var model = Spawn(new Model(), new Animated(), new PurrNet.Cheetah.Builtins.Transform()).GetComponent<Model>();
        Spawn(new Hero { model = model.GetComponent<PurrAnimator>() }, new PurrNet.Cheetah.Builtins.Transform());
    }
}
