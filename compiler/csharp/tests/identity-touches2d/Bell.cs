// A bell that rings as it lands, on this machine alone: its OnCollisionEnter2D is marked [On<T>, Local], a handler of
// the same touch that runs at this machine's frame and changes nothing of the match, only its own [Local] count.

using PurrNet.Cheetah;
using UnityEngine;

public class Bell : SimulatedIdentity
{
    [Local] public int rings;

    [On<Events.Touched2D>, Local]
    void OnCollisionEnter2D(Collision2D collision) => rings += 1;
}
