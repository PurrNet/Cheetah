// Plain C# the simulation runs, with a `goto case` and a local function that uses its class.
public static class Score
{
    static int Base() => 10;

    public static int Of(int phase)
    {
        int With(int more) => Base() + more;
        switch (phase % 3)
        {
            case 0:
                return With(1);
            case 1:
                phase += 2;
                goto case 0;
            default:
                return With(phase);
        }
    }
}
