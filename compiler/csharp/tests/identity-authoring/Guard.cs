// Unity's authoring messages set what an entity starts with, and so may the class's own methods they call: one the match
// runs too (Initialize), one they alone do (Recount), one through another (Clamp), and a static one.

using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

public class Guard : SimulatedIdentity
{
    public float speed = 5f;
    public int lives;
    public int kept;

    void Reset() => Initialize();

    void OnValidate()
    {
        Initialize();
        this.Recount();
        Widen(this);
    }

    public void Initialize()
    {
        if (lives == 0) lives = 3;
        Clamp();
    }

    void Clamp() => speed = Mathf.Max(speed, 1f);
    void Recount() => kept = lives * 2;
    static void Widen(Guard guard) => guard.kept++;

    [On<Events.PlayerJoined>]
    static void Begin() => Match.Spawn(new Guard());

    [Simulate]
    void Walk()
    {
        if (Input.GetKeyDown(KeyCode.R)) Initialize();
        transform.localPosition += Vector3.forward * speed * Match.deltaTime;
    }
}
