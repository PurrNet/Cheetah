using PurrNet.Cheetah;

public class CameraRig : SimulatedIdentity
{
    public int followed;
    public int finalized;
    public int preStep;
    public int postStep;

    [Simulate, After<Player>]
    void Follow() => followed += 1;

    [Simulate, After(Stages.Tick)]
    void Finalize() => finalized += 1;

    [Simulate, Before(Stages.Physics)]
    void PreStep() => preStep += 1;

    [Simulate, After(Stages.Physics)]
    public void PostStep() => postStep += 1;

    [Simulate, After(Stages.Physics), Before(nameof(Mover.Steady))]
    void Watch() => postStep += 2;
}
