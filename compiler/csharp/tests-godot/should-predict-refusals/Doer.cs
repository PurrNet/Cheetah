using System.Collections.Generic;
using System.Threading.Tasks;
using Godot;
using PurrNet.Cheetah;

// A [ShouldPredict] method only reads the match: what one can't do or read, in Godot's words
public partial class Doer : SimulatedCharacterBody3D
{
    [Signal] public delegate void HitEventHandler(int amount);

    [Export] public PackedScene Scene;
    public PlayerID Target;
    public int Hp;
    public List<int> Items = new();
    [Local] public float Shown;
    public AnimationPlayer Player;
    public Doer Other;

    [ShouldPredict] int WrongReturn(PlayerID player) => 1; // expect: PCS0620
    [ShouldPredict] bool NoPlayer() => Hp > 3; // expect: PCS0620
    [ShouldPredict] async Task<bool> Waits(PlayerID player) { await ToSignal(GetTree().CreateTimer(1), "timeout"); return true; } // expect: PCS0620
    [ShouldPredict, Simulate] bool Both(PlayerID player) => true; // expect: PCS0010

    [ShouldPredict] bool Sets(PlayerID player) { Hp = 3; return true; } // expect: PCS0621
    [ShouldPredict] bool Adds(PlayerID player) { Items.Add(3); return true; } // expect: PCS0621
    [ShouldPredict] bool Moves(PlayerID player) { Position = Vector3.Zero; return true; } // expect: PCS0621
    [ShouldPredict] bool MovesPart(PlayerID player) { GlobalPosition += Vector3.Up; return true; } // expect: PCS0621
    [ShouldPredict] bool Speeds(PlayerID player) { Velocity = Vector3.Up; return true; } // expect: PCS0621
    [ShouldPredict] bool Slides(PlayerID player) => MoveAndSlide(); // expect: PCS0621
    [ShouldPredict] bool Turns(PlayerID player) { RotateY(1); return true; } // expect: PCS0621
    [ShouldPredict] bool Spawns(PlayerID player) { AddSibling(Scene.Instantiate<Doer>()); return true; } // expect: PCS0621
    [ShouldPredict] bool Frees(PlayerID player) { QueueFree(); return true; } // expect: PCS0621
    [ShouldPredict] bool Emits(PlayerID player) { EmitSignal(SignalName.Hit, 3); return true; } // expect: PCS0621
    [ShouldPredict] bool Rolls(PlayerID player) => GD.Randf() > 0.5f; // expect: PCS0621
    [ShouldPredict] bool RollsRange(PlayerID player) => GD.RandRange(0, 3) == 1; // expect: PCS0621
    [ShouldPredict] bool Prints(PlayerID player) { GD.Print("asked"); return true; } // expect: PCS0621
    [ShouldPredict] bool Plays(PlayerID player) { Player.Play("hit"); return true; } // expect: PCS0621
    [ShouldPredict] bool Hides(PlayerID player) { Visible = false; return true; } // expect: PCS0621

    [ShouldPredict] bool OfLocal(PlayerID player) => Shown > 3; // expect: PCS0622
    [ShouldPredict] bool OfKeys(PlayerID player) => Input.IsActionPressed("jump"); // expect: PCS0622
    [ShouldPredict] bool OfView(PlayerID player) => GetViewport().GetCamera3D().GlobalPosition.Length() < 3; // expect: PCS0622
    [ShouldPredict] bool OfOwner(PlayerID player) => IsOwner; // expect: PCS0622
    [ShouldPredict] bool OfFrames(PlayerID player) => GetProcessDeltaTime() > 3; // expect: PCS0200
    [ShouldPredict] bool OfVisible(PlayerID player) => Visible; // expect: PCS0510
    [ShouldPredict] bool OfNode(PlayerID player) => IsInstanceValid(Other) && Other.Target == player; // expect: PCS0200
    [ShouldPredict] bool OfClock(PlayerID player) => Godot.Time.GetTicksMsec() > 3; // expect: PCS0588
}
