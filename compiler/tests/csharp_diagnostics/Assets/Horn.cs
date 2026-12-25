using PurrNet.Cheetah;

public struct Ring { }
public static class Horn
{
    [On<Ring>]
    static void Heard() { }
}
