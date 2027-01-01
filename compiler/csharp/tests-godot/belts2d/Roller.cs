using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

public partial class Roller : SimulatedAnimatableBody2D
{
    [Export] public Roller Next;
    [Export] public StaticBody2D Ground;

    [Simulate]
    void Step()
    {
        if (Next == null || Ground == null)
        {
            Match.Spawn(new Roller());
            return;
        }
        ConstantLinearVelocity = new Vector2(120, 0);
        ConstantAngularVelocity++;
        Next.ConstantAngularVelocity = ConstantAngularVelocity * 2f;
        Ground.ConstantLinearVelocity = new Vector2(Next.ConstantLinearVelocity.Y, 0);
        SetDeferred(StaticBody2D.PropertyName.ConstantLinearVelocity, Next.ConstantLinearVelocity);
    }
}
