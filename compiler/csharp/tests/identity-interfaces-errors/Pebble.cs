using PurrNet.Cheetah;

// Implements IAgain again, with an Again that hides Rock's
public class Pebble : Rock, IAgain
{
    public new void Again() { hp += 2; } // expect: PCS0501
}
