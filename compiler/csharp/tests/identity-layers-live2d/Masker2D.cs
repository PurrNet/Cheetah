// On layer 9, at rest on the floor; on its tenth tick it sets its layer's row to meet every layer but Default
// (Physics2D.SetLayerCollisionMask), and on its thirteenth to meet every layer, by a method of its own that a [Simulate]
// method calls: it sinks into the floor for three ticks and is pushed back out onto it. Default's row and layer 9's,
// as GetLayerCollisionMask reads them, are kept each tick by a method that only reads them: Unity's keeps the matrix
// the same both ways, so Default's row loses layer 9's bit with it.

using PurrNet.Cheetah;
using UnityEngine;

public class Masker2D : SimulatedIdentity
{
    public int ticks;
    public int defaultRow;
    public int row;

    [Simulate]
    void Mask()
    {
        ticks += 1;
        if (ticks == 10)
            Row(~1);
        if (ticks == 13)
            Row(-1);
        Read();
    }

    void Row(int mask) => Physics2D.SetLayerCollisionMask(9, mask);

    void Read()
    {
        defaultRow = Physics2D.GetLayerCollisionMask(0);
        row = Physics2D.GetLayerCollisionMask(9);
    }
}
