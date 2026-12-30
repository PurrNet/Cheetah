using PurrNet.Cheetah;

public class Claw : SimulatedIdentity
{
    public int sharp = 4;

    public int Grip => sharp + GetComponent<Arm>().force;
}
