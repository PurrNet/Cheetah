// A class whose only use of its Transform is a View handed where it stands. The read is the simulation's: with the
// View, a Marker's entities keep a Transform, and with the View deleted they keep none. What the simulation computes
// is the same either way. And a View that reads a [Local] field, which is this machine's: it is read from the object
// when the View plays, and the simulation is handed nothing for it.
using PurrNet.Cheetah;
using UnityEngine;

public partial class Marker : SimulatedIdentity
{
    public int hits;
    public int strikes;
    [Local] public float glow;
    public Board board;

    [On<Struck>]
    void OnStruck(Struck struck)
    {
        hits += struck.damage;
        strikes += 1;
        View(() =>
        {
            board.Mark(transform.position, hits);
            board.Glow(glow);
        });
        // The marker is gone at its seventh strike: its last View is sent in the tick that destroys it
        if (strikes == 7)
            Destroy(gameObject);
    }
}

public class Board : MonoBehaviour
{
    public Vector3 marked;
    public int count;
    public float glowing;
    public void Mark(Vector3 place, int hits) { marked = place; count = hits; }
    public void Glow(float glow) => glowing = glow;
}
