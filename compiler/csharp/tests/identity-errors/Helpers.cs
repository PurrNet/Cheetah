// The class named after the file is the file's script class, whatever it is: an identity beside a static class of
// the file's name is none.

using PurrNet.Cheetah;

public static class Helpers
{
    public static int Twice(int value) => value * 2;
}

public class Tagged : SimulatedIdentity { public int tag; } // expect: PCS0526
