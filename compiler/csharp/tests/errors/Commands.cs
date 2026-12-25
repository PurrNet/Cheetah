// Two classes' commands of one name are two commands (../static-classes), called through the one PurrCommands of their
// namespace by what they take: where they take the same, C# has one method for both, which is said at the second.

using PurrNet;
using PurrNet.Cheetah;

public struct Cannon : IComponent { public int shots; }

public static class Cannons
{
    [Command] static void Shoot(int shots, ref Cannon cannon, [Sender] PlayerID sender) => cannon.shots += shots;
}

public static class Mortars
{
    [Command] static void Shoot(int shots, ref Cannon cannon, [Sender] PlayerID sender) => cannon.shots -= shots; // expect: PCS0019
    [Command] static void Shoot(float power, ref Cannon cannon, [Sender] PlayerID sender) => cannon.shots = (int)power; // expect: PCS0019
}

// A marked method where nothing runs it: only a class's are
public struct Shell : IComponent
{
    public int speed;
    [Simulate] static void Fly(ref Shell shell) => shell.speed += 1; // expect: PCS0039
}

public interface IFired
{
    [Command] void Fire(int by); // expect: PCS0039
}

public static class Fuses
{
    static int Lit() => 1;

    // What a static property can't be read in place of
    static int Burning => Lit() + 1;

    [Simulate] static void Burn(ref Cannon cannon) => cannon.shots = Burning; // expect: PCS0537
}
