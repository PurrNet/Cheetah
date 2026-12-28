using PurrNet.Cheetah.Unity;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public struct Aim : IInput
{
    [Absolute] public Vector3 at;       // kept while a late player's input is guessed
    [DontExtrapolate] public bool fire; // let go at once
    [Accumulate] public Vector2 kick;   // added up until a tick takes it
    [Accumulate] public bool reload;    // true in one tick
}
