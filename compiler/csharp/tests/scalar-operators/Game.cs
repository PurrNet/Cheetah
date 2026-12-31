using PurrNet.Cheetah;

public struct Main : IScene { }
public struct Scalars : ISingleton
{
    public long ticks;
    public float time;
    public bool active, ready;
    public byte index;
    public char letter;
    public int code;
}

public static class Logic
{
    [Simulate]
    static void Step(ref Scalars s)
    {
        s.active = (s.active & s.ready) ^ (s.active | s.ready);
        s.active &= s.ready;
        s.active |= s.ready;
        s.active ^= s.ready;
        s.code = s.active ? s.index : s.letter;
        s.code = +s.index + +s.letter;
        s.code = - -s.code;
        s.letter = (char)s.ticks;
        s.letter = (char)s.time;
        s.letter = s.active ? '\u00E9' : '\x41';
        s.letter = s.ready ? '\a' : '\n';
        s.time = +s.ticks;
        s.time += s.ticks;
        s.time = s.ready ? s.time + s.ticks : s.ticks;
        s.time %= 360;
        s.time = s.ticks % s.time;
    }
}
