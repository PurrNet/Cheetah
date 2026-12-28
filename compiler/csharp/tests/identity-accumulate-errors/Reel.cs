// What [Accumulate] can't be on, said where the C# has it
using PurrNet.Cheetah;
using UnityEngine;

public enum Stance { Standing, Crouched }

public struct Reel : IInput
{
    [Accumulate] public Vector2 look;             // As it is meant
    [Accumulate] public bool jump;
    [Accumulate] public Stance stance;            // It doesn't add up
    [Accumulate] public float turn = 1f;          // A tick with nothing new has 0
    [Accumulate, Absolute] public Vector3 at;     // What moved, and where it is
    [Accumulate, DontExtrapolate] public int steps; // It is never guessed as it is

    public Reel(int _) { }
}

public class Rod : SimulatedIdentity
{
    [Accumulate] public float line;               // No input's

    [Simulate] void Wind(in Reel reel)
    {
        line += reel.look.x + reel.turn + reel.steps + reel.at.x;
        if (reel.jump || reel.stance == Stance.Crouched) line = 0f;
    }
}
