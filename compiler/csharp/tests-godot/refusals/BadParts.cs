using Godot;
using PurrNet.Cheetah;

// What Godot's values have that the match's haven't, each with what to write instead
public partial class BadParts : SimulatedIdentity
{
    public Vector3 Speed;
    public Vector2 Flat;
    public Color Tint;
    public string Shade;
    public Node3D Touched;
    public int Hits;

    [Simulate]
    void Numbered()
    {
        for (int i = 0; i < 3; i++) Speed[i] *= 0.5f; // expect: PCS0200
        Speed %= 2f; // expect: PCS0200
        Flat = Flat % new Vector2(1, 2); // expect: PCS0200
    }

    [Simulate]
    void Tinted()
    {
        Tint = new Color(Shade); // expect: PCS0200
        Tint = new Color("oringe"); // expect: PCS0200
    }

    [Simulate]
    void Moved()
    {
        var frame = new Transform3D(Basis.Identity, Speed);
        Speed = frame.Origin + frame * Speed; // expect: PCS0200
        Speed = new Transform3D(Basis.Identity, Speed) * Speed; // expect: PCS0200
    }

    [Simulate]
    void Asked()
    {
        if (Touched is AnimatableBody3D lift) Hits++; // expect: PCS0130
        if (Touched is MeshInstance3D) Hits++; // expect: PCS0130
    }
}
