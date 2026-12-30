using PurrNet.Cheetah;

public class Boss : Fighter
{
    public int Rage;

    [Simulate]
    void Calm()
    {
        Harden(this, 0.5f);
        if (Damage.Weak(this)) Rage--;
    }
}
