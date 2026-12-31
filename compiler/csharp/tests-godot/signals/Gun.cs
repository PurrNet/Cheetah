using Godot;
using PurrNet.Cheetah;

// The names Godot's generators write beside a script (SignalName, MethodName, PropertyName, a signal's event and its EmitSignal),
// which purr-cs reads the script with too
public partial class Gun : SimulatedIdentity
{
    [Signal] public delegate void FiredEventHandler(int left, Vector3 from);
    [Signal] public delegate void EmptyEventHandler();

    [Export] public int Rounds = 6;

    public override void _Ready()
    {
        Fired += OnFired;
        Empty += () => CallDeferred(MethodName.Reload);
        Connect(SignalName.Fired, Callable.From<int, Vector3>(OnFired));
    }

    [Simulate]
    void Step()
    {
        if (Rounds == 0) return;
        Rounds--;
        int left = Rounds;
        var from = Position;
        View(() => EmitSignal(SignalName.Fired, left, from));
        if (left == 0) View(() => EmitSignalEmpty());
    }

    void OnFired(int left, Vector3 from) => GD.Print(left, from, Get(PropertyName.Rounds), HasSignal(BigGun.SignalName.Overheated));
    void Reload() => GD.Print(BigGun.SignalName.Fired);
}

namespace Heavy
{
    public partial class Rack<T> : Node where T : Node
    {
        [Signal] public delegate void TakenEventHandler(T what);
        public void Take(T what) { Taken += _ => { }; EmitSignal(SignalName.Taken, what); }
    }
}
