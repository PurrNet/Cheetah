using PurrNet.Cheetah;

public class Turret : SimulatedIdentity
{
    public Health target;                         // set in the Inspector, or by code
    public int power;

    // The test and the write are one Edit, which is skipped where the entity is gone or has no Health: the change
    // is put off to the end of the system, and the turrets run on every thread
    [Simulate]
    void Shoot()
    {
        if (target == null) return;
        target.value -= power * 2;
    }
}
