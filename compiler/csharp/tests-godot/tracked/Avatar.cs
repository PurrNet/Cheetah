using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// A headset and two hands in the player's input, by Godot's names: kept, made and changed, and one sent coarser
[assembly: Settings(title = "Tracked", tickRate = 60)]

public struct Rig : IInput
{
    public TrackedTransform Head, LeftHand;
    [Precision(0.001f)] public TrackedTransform RightHand;
    public Vector2 Move;
}

public struct Main : IScene { }

public partial class Avatar : SimulatedIdentity
{
    public Vector3 Head, Left, Right;
    public Quaternion Look;
    public TrackedTransform Kept;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined) => Spawn(new Avatar(), new Owner { player = joined.Player });

    [Simulate]
    void Follow(Rig rig)
    {
        Position += Quaternion * new Vector3(rig.Move.X, 0, rig.Move.Y) * DeltaTime;
        Head = InWorld(rig.Head);
        Look = Quaternion * rig.Head.Rotation;
        Left = InWorld(rig.LeftHand);
        Right = InWorld(rig.RightHand);
        Kept = new TrackedTransform(rig.Head.Position, Quaternion.Identity);
        Kept.Position += Vector3.Up;
        if (rig.Move.X > 0)
            Kept = new TrackedTransform { Position = rig.LeftHand.Position, Rotation = rig.LeftHand.Rotation };
    }

    // Where a menu, or a script of this machine's, says the object was let go
    [Command, WithOwnership]
    public void PutDown(TrackedTransform at) => Kept = at;

    Vector3 InWorld(TrackedTransform hand) => Position + Quaternion * hand.Position;
}
