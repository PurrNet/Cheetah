// Unity's math where the lowering writes an argument beside an operator, or would write it twice, or sets the value
// a method changes, or takes one of Unity's vectors as another: each lowers to Purr that means what the C# says.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public struct Turn : IComponent
{
    public Vector3 angles;
    public Vector3 drift;
    public Vector3 aim;
    public Quaternion rotation;
    public float angle;
    public float speed;
    public float blend;
    public Color tint;
    public Vector2Int cell;
    public Vector2 flat;
    public Vector4 wide;
}

public struct Main : IScene { }

public static class Turns
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Turn { speed = 1 });

    // An argument that is a sum stays one argument: `(a + b) * degrees`, not `a + b * degrees`
    [Simulate]
    static void Parentheses(ref Turn turn)
    {
        turn.rotation = Quaternion.Euler(turn.angles + turn.drift);
        turn.rotation = Quaternion.AngleAxis(turn.angle + turn.speed, turn.aim);
        turn.blend = Mathf.LerpUnclamped(turn.angle - 1, turn.speed + 1, turn.blend * 2);
        turn.aim = Vector3.LerpUnclamped(turn.aim - turn.drift, turn.aim + turn.drift, turn.blend + 0.5f);
        turn.aim = Vector3.Lerp(turn.aim - turn.drift, turn.aim + turn.drift, turn.blend);
        turn.aim = Vector3.Scale(turn.aim + turn.drift, turn.angles - turn.drift);
        turn.tint = Color.Lerp(turn.tint * 0.5f, Color.red, turn.blend);
        // In parentheses already, one name, or a sign before a name: none added
        turn.rotation = Quaternion.Euler((turn.angles + turn.drift));
        turn.rotation = Quaternion.Euler(turn.angles);
        turn.rotation = Quaternion.Euler(-turn.angles);
    }

    // An `a` that is worked out is worked out once: a roll written twice would be two rolls
    [Simulate]
    static void Once(ref Turn turn)
    {
        turn.blend = Mathf.LerpUnclamped(UnityEngine.Random.value, 1, turn.blend);
        turn.aim = Vector3.Lerp(UnityEngine.Random.onUnitSphere, turn.aim, turn.blend);
        turn.tint = Color.LerpUnclamped(Pick(turn.blend), Color.blue, turn.blend);
    }

    static Color Pick(float t) => t > 0.5f ? Color.red : Color.green;

    // A method that changes the value it is called on sets that value
    [Simulate]
    static void InPlace(ref Turn turn)
    {
        turn.aim.Normalize();
        turn.aim.Scale(turn.drift + Vector3.one);
        turn.drift.Set(turn.angle, 0, turn.speed);
        turn.rotation.Normalize();
        turn.rotation.SetLookRotation(turn.aim);
        turn.cell.Clamp(Vector2Int.zero, new Vector2Int(9, 9));
    }

    // Unity's angles are degrees, its tests allow a rounding error, and a vector made of fewer numbers has zeros
    [Simulate]
    static void Unitys(ref Turn turn)
    {
        turn.angle = Mathf.MoveTowardsAngle(turn.angle, 90, turn.speed);
        turn.angle = Vector3.SignedAngle(turn.aim, Vector3.forward, Vector3.up);
        turn.rotation = Quaternion.RotateTowards(turn.rotation, Quaternion.LookRotation(turn.aim), turn.speed);
        if (turn.rotation == Quaternion.identity || turn.tint != Color.white)
            turn.blend = turn.rotation.w + Mathf.Min(turn.angle, turn.speed, turn.blend);
        turn.aim = new Vector3(turn.angle, turn.speed);
        turn.blend = Vector3.Dot(in turn.aim, in turn.drift);
        turn.tint = Color.orange;
    }

    static float Across(Vector3 a, Vector2 b) => a.x * b.x;

    // One of Unity's vectors where another is taken: parts dropped from the end, or zeros added, as Unity does
    [Simulate]
    static void Converts(ref Turn turn)
    {
        turn.aim = turn.flat;
        turn.aim += (Vector3)(turn.flat * turn.speed);
        turn.flat = turn.aim + turn.drift;
        turn.flat = (Vector2)turn.aim * 2;
        turn.wide = turn.flat;
        turn.aim = turn.wide;
        turn.flat = turn.cell;
        turn.flat = (Vector2)turn.cell * 0.5f;
        turn.wide = turn.tint;
        turn.tint = turn.wide * 2;
        turn.blend = Across(turn.flat, turn.aim) + Vector3.Dot(turn.flat, turn.aim);
    }

    // Unity's three logs are the simulation's one: a warning and an error are lines that say they are one
    [Simulate]
    static void Says(in Turn turn)
    {
        if (turn.speed < 0) UnityEngine.Debug.Log("backwards");
        if (turn.speed < -10) UnityEngine.Debug.LogWarning($"fast backwards: {turn.speed}");
        if (turn.speed < -100) UnityEngine.Debug.LogError(turn.speed);
    }
}
