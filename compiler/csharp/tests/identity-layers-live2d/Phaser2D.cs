// On layer 8, at rest on the floor (Default) until its tenth tick, when it says layers 8 and Default never meet
// (Physics2D.IgnoreLayerCollision): it parts from the floor in that tick's step and falls through it as through nothing.
// What it reads of the two layers each tick, after its own call, is kept, either way round: false to the ninth tick and
// true from the tenth. On its twentieth it says layer 41 meets none, which changes nothing (as a shift, 41 is 9, whose
// bit Default's row has then). On its fortieth, far below the floor, it moves to layer 11 (`gameObject.layer`), whose
// filter meets every layer and is `layered`, as every 2D collider's is where the code changes the matrix.

using PurrNet.Cheetah;
using UnityEngine;

public class Phaser2D : SimulatedIdentity
{
    public int ticks;
    public bool apart;
    public bool apartBack;

    [Simulate]
    void Phase()
    {
        ticks += 1;
        if (ticks == 10)
            Physics2D.IgnoreLayerCollision(8, 0);
        if (ticks == 20)
            Physics2D.IgnoreLayerCollision(ticks + 21, 0);
        if (ticks == 40)
            gameObject.layer = 11;
        apart = Physics2D.GetIgnoreLayerCollision(8, 0);
        apartBack = Physics2D.GetIgnoreLayerCollision(0, 8);
    }
}
