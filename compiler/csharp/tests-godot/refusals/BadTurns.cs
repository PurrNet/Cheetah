using Godot;
using PurrNet.Cheetah;

public partial class ItemData : Resource
{
    [Export] public int Damage = 3;
}

// A Resource of the game's, and Godot's own methods and numbers: what to write instead, each of which compiles
// (../refusal-fixes)
public partial class BadTurns : SimulatedRigidBody3D
{
    [Signal] public delegate void StruckEventHandler(int left);
    [Export] public ItemData Item; // expect: PCS0910
    [Export] public BadTurns Other;
    public int Hp;

    [Simulate]
    void Turn()
    {
        Hp -= Item.Damage; // expect: PCS0542
        LookAt(Vector3.Zero); // expect: PCS0200
        LookAt(Vector3.Zero, Vector3.Up); // expect: PCS0200
        LookAt(Vector3.Zero, useModelFront: true); // expect: PCS0200
        LookAt(Vector3.Zero, useModelFront: Hp > 1); // expect: PCS0200
        Rotate(Vector3.Up, 0.1f); // expect: PCS0200
        RotateX(0.1f); // expect: PCS0200
        RotateY(0.1f); // expect: PCS0200
        RotateZ(0.1f); // expect: PCS0200
        RotateObjectLocal(Vector3.Up, 0.1f); // expect: PCS0200
        Translate(Vector3.One); // expect: PCS0200
        TranslateObjectLocal(Vector3.One); // expect: PCS0200
        GlobalTranslate(Vector3.One); // expect: PCS0200
        var near = ToLocal(Vector3.One); // expect: PCS0200
        EmitSignal("hit", Hp); // expect: PCS0200
        Other.EmitSignal("hit", Hp); // expect: PCS0200
        EmitSignalStruck(Hp); // expect: PCS0200
        EmitSignal(SignalName.Struck, Hp); // expect: PCS0548
        Other.RotateY(0.1f); // expect: PCS0200
        Hp = (int)(CollisionLayer >> 1); // expect: PCS0300
        Hp = (int)(Other.CollisionMask + 1); // expect: PCS0300
    }
}
