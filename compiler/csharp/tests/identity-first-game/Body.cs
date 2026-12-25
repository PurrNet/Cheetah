using PurrNet.Cheetah;
using UnityEngine;

public partial class Body : SimulatedIdentity
{
    [Position] public Vector2 position;
    public Vector2 velocity;
    public float radius = 20;
    [Local] public Vector2 shown; // Where this machine shows it and in which color
    [Local] public Color shade;

    // system Body_Steer(mut Body body, Controls input, with Owner)
    [Simulate, With<Owner>]
    void Steer(in Controls input) =>
        velocity = input.move.normalized * 250;

    // system Body_Move(mut Body body, Time time): the tick's clock, with no parameter
    [Simulate]
    void Move() =>
        position += velocity * Match.deltaTime;
}
