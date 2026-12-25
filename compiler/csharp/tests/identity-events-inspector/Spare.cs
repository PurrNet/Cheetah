using PurrNet.Cheetah;

// Wired to Health.onHit in the Inspector, and destroyed by the Manager at its second hit: not called after
public class Spare : SimulatedIdentity
{
    public int noted;

    public void Note() => noted += 1;
}
