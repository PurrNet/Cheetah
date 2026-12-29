using PurrNet.Cheetah;

public partial class Boss : Enemy
{
    public int Rests;

    [On<Events.TargetReached>]
    void Rest()
    {
        Rests++;
        if (Target != null) Flee(Target.Position);
    }
}
