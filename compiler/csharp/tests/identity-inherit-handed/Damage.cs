using PurrNet.Cheetah;

public static class Damage
{
    public static void Hurt(Fighter f, int by) { f.Health -= by; }
    public static bool Weak(Fighter f) => f.Health < 20;
    // ...and handed on to another
    public static void Twice(Fighter f, int by) { Hurt(f, by); Hurt(f, by); }
}
