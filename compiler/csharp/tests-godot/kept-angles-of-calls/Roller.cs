using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "KeptAnglesOfCalls", tickRate = 60)]

namespace Game;

public struct Main : IScene { }

// Turns and moves nodes that a call or a changing index finds: each is found once, however often the line's Purr names it
public partial class Roller : SimulatedIdentity
{
    [Export] public Node3D Arm;
    [Export] public Node3D Leg;
    [Export] public Node3D[] All;
    public int Trace;
    public Vector3 Seen;

    Node3D Pick(int k) { Trace = Trace * 10 + k; return Arm; }
    Vector3 At(int k) { Trace = Trace * 10 + k; return new Vector3(k, 0, 0); }
    bool Is(int k) { Trace = Trace * 10 + k; return k > 1; }

    [Simulate]
    void Move()
    {
        Pick(1).GlobalPosition = At(2); // expect: PCS0938
        if (Is(3))
            Pick(4).GlobalPosition = At(5);
        else
            Pick(6).GlobalPosition += At(7);
        (Is(1) ? Pick(2) : Pick(3)).GlobalPosition = At(4); // expect: PCS0938
        Seen = Arm.GlobalPosition = At(5); // expect: PCS0938
        int i = 0;
        while (i < 2)
            All[i++].GlobalPosition = At(i); // expect: PCS0938
        for (int j = 0; j < 2; Arm.GlobalPosition = At(j), j++)
            Trace++;
    }

    [Simulate]
    void Turn()
    {
        Pick(1).Rotation = At(2); // expect: PCS0938
        Pick(3).Rotation += At(4);
        if (Is(5))
            Pick(6).RotationDegrees *= 2;
        Pick(7).GlobalRotation = At(8);
        if (Is(1))
            Pick(2).Quaternion = Quaternion.Identity;
        Pick(3).Rotation = Pick(4).Rotation;
        Seen = Pick(5).Rotation + Pick(6).RotationDegrees;
    }

    // Neither has any other need of the world
    [Simulate]
    void Hang() => Arm.Reparent(Leg); // expect: PCS0938

    [Simulate]
    void Swap()
    {
        if (Is(1))
            Pick(2).Reparent(Pick(3)); // expect: PCS0938
        foreach (var one in All)
            one.Reparent(Leg); // expect: PCS0938
    }
}
