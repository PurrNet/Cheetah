// Unity saves one script class for a file: the class named after the file, else the first declared in it. An
// identity that is neither would be a missing script on a prefab: the message names the file to move it to.

using PurrNet.Cheetah;

public class Crowd : SimulatedIdentity
{
    public int size;

    // Declared inside another class, an identity is no file's script class
    public class Member : SimulatedIdentity { public int place; } // expect: PCS0526
}

public class Extra : SimulatedIdentity { public int more; } // expect: PCS0526
