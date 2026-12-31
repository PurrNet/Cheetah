using Godot;

public abstract class WolfState
{
    public abstract void Tick(Wolf wolf);
}

public class WanderState : WolfState
{
    public override void Tick(Wolf wolf)
    {
        wolf.Walk(Vector3.Forward);
        if (wolf.Late() && wolf.Grounded())
            wolf.Go(new HuntState());
    }
}

public class HuntState : WolfState
{
    public int looks;

    public override void Tick(Wolf wolf)
    {
        looks++;
        wolf.seen = wolf.Pack();
        wolf.Walk(Vector3.Back * looks);
    }
}
