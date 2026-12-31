using Godot;
using PurrNet.Cheetah;

// One under another script, whose names are under its
public partial class BigGun : Gun
{
    [Signal] public delegate void OverheatedEventHandler();
    public partial class Barrel : Node3D
    {
        [Signal] public delegate void BentEventHandler();
        public void Bend() => EmitSignal(SignalName.Bent);
    }
}
