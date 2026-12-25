using System.Collections;
using PurrNet.Cheetah;

public class Wizard : Caster
{
    public int wit = 4;

    protected override int Cost => wit;

    protected override void Chime(int by)
    {
        wit += 1;
        chimed += by * 100;
    }

    protected override IEnumerator Chant()
    {
        chanted += 100;
        yield return null;
        chanted += 1000;
    }

    protected override void Fizzle() => fizzled += wit;
}
