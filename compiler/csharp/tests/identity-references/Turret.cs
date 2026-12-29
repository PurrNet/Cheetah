using PurrNet.Cheetah;

public class Turret : SimulatedIdentity
{
    public Health target;                         // set in the Inspector, or by code
    public int power;

    // The test is asked in the row, and the change is put off to the end of the system: the turrets run on every thread
    [Simulate]
    void Shoot()
    {
        if (target == null) return;
        target.value -= power * 2;
    }
}
