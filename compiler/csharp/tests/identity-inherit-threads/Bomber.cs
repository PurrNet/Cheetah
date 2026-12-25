public class Bomber : Unit
{
    protected override void Hit()
    {
        if (gear != null) gear.hits += 1;
    }
}
