public class Tool
{
    public int edge;

    public virtual int Use() => edge;
}

public class Axe : Tool
{
    public void Sharpen(int by) { edge += by; }
    public override int Use() => edge * 2;
}

public class Threat
{
    public int anger;
}
