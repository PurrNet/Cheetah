// A headset and two hands in the player's input, each a TrackedTransform: kept, copied, made and changed,
// and one sent coarser than the others.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Tracked", maxPlayers = 4)]

public struct Hands
{
    public TrackedTransform left;
    [Precision(0.001f)] public TrackedTransform right;
}

public struct Rig : IInput
{
    public TrackedTransform head;
    public Hands hands;
    [Precision(0.01f), DontExtrapolate] public TrackedTransform hips;
    public Vector2 move;
}

public struct Main : IScene { }

public class Avatar : SimulatedIdentity
{
    public Vector3 head, left, right;
    public Quaternion look;
    public TrackedTransform kept;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined) => Spawn(new Avatar(), new Owner { player = joined.player });

    [Simulate]
    void Follow(Rig rig)
    {
        transform.position += transform.rotation * new Vector3(rig.move.x, 0, rig.move.y) * deltaTime;
        head = transform.TransformPoint(rig.head.position);
        look = transform.rotation * rig.head.rotation;
        left = InWorld(rig.hands.left);
        right = InWorld(rig.hands.right);
        kept = rig.hips;
        kept.position += Vector3.up;
        var hand = new TrackedTransform(rig.head.position, Quaternion.identity);
        hand.position.y = 0;
        if (rig.move.x > 0)
            kept = new TrackedTransform { position = hand.position, rotation = rig.head.rotation };
        else if (rig.move.y > 0)
            kept = new TrackedTransform(rotation: hand.rotation, position: hand.position);
    }

    // Where a menu, or a script of this machine's, says the object was let go
    [Command, WithOwnership]
    public void PutDown(TrackedTransform at) => kept = at;

    Vector3 InWorld(TrackedTransform hand) => transform.TransformPoint(hand.position);
}
