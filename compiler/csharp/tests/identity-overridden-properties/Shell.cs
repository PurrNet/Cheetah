using PurrNet.Cheetah;

// Read by the snail it's on. One that's alone needs no Snail: nothing reads its guard
public class Shell : SimulatedIdentity
{
    public int thick = 2;

    public int Guard => thick + GetComponent<Snail>().age;
}
