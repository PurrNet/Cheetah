// Unity's AnimationCurve and Gradient in the simulation's code:
// the keys the Inspector set are baked into the build, rows.tprefab and objects.tprefab holding them as
// Unity's bake writes them, and `Evaluate` is worked out by the simulation's own math, the same bits on every
// machine. compiler/tests/e2e/identity_curves_run_test.c ticks what this lowers to.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Curves", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

// A ScriptableObject's curve and gradient: a row's
[CreateAssetMenu]
public class WaveSettings : ScriptableObject
{
    public AnimationCurve spawnsPerSecond;
    public Gradient tint;
}

// ...and a curve in a struct of the game's
[System.Serializable]
public struct Leg
{
    public AnimationCurve height;
    public float length;
}
