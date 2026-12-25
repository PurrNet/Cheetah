// An override marked where its base method isn't, an override whose body changes the simulation, and a class with a
// [ViewCall] that isn't partial.
using UnityEngine;
using PurrNet.Cheetah;

public partial class Squire : Warden
{
    [ViewCall] protected override void Unmarked() { }              // expect: PCS0554

    protected override void Marked() => Send(new Struck { amount = 2 }); // expect: PCS0553
}
