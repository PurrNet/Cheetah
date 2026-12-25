using PurrNet.Cheetah;
using UnityEngine;

// Its own `Shimmer`, hiding Shimmers's: C# would call Shimmers's through a Shimmers, Unity its own
public class Brighter : Shimmers
{
    public new void Shimmer() { } // expect: PCS0501
}
