using Godot;
using PurrNet.Cheetah;

// A character that crouches, by its own shapes, and whose mask its code sets
public partial class Hero : SimulatedCharacterBody3D
{
    [Export] public Vault Near;
    public bool Crouched;

    [Command, WithOwnership]
    public void Crouch(bool down)
    {
        Crouched = down;
        GetNode<CollisionShape3D>("Standing").Disabled = down;
        GetNode<CollisionShape3D>("Low").Disabled = !down;
    }

    [Simulate]
    void Walk()
    {
        SetCollisionMaskValue(2, true);
        if (Near != null && Crouched) Near.Door.Disabled = true;
        MoveAndSlide();
    }
}
