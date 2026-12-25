using PurrNet.Cheetah;

// A trigger the crate sits in, which hears it in Unity's words: no parting as the crate goes
// off, its handler of Parted starting
//   if (world.Has<UnityEngine.Inactive>(this) || world.Has<UnityEngine.Inactive>(p.other)) return;
// as a Unity exit's does, and the touch again as it is back
public class Plate : SimulatedIdentity
{
    public int enters, exits;

    [On<Events.Touched>]
    void OnTouched(Events.Touched t) => enters += 1;

    [On<Events.Parted>]
    void OnParted(Events.Parted p) => exits += 1;
}
