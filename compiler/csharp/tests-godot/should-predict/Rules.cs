using Godot;
using PurrNet.Cheetah;

public static class Rules
{
    [ShouldPredict]
    static bool Homing(Rocket rocket, Round round, PlayerID player) => rocket.Target == player && rocket.Speed > 1 && !round.Over;
}
