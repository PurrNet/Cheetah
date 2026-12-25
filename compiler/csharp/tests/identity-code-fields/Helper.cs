using PurrNet.Cheetah;

// Another object whose method a Door keeps: called for it while it is there, and not after it is destroyed
public class Helper : SimulatedIdentity
{
    public static int waved;

    public void Wave() { waved += 1; }
}
