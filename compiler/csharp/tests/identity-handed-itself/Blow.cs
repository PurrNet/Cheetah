// A struct's method, which its caller hands what it changes
public struct Blow
{
    public int power;

    public int Hurt(Duelist from)
    {
        from.target.hp -= power; // expect: PCS0938
        return from.hp;
    }
}
