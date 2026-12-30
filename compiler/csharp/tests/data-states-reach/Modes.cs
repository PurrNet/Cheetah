using PurrNet.Cheetah;

public abstract class Mode
{
    public int ticks;
    public virtual void Enter(Cat cat) => cat.entered++;
    public abstract void Tick(Cat cat);
    public virtual void Exit(Cat cat) { }
}

public class Rest : Mode
{
    public override void Tick(Cat cat)
    {
        ticks++;
        if (cat.Rested() && cat.Grounded())
            cat.Go(new Look());
    }

    public override void Exit(Cat cat) => cat.left++;
}

public class Look : Mode
{
    public override void Tick(Cat cat)
    {
        ticks++;
        cat.target = cat.Closest();
        if (cat.target != null)
            cat.Go(new Chase());
    }
}

public class Chase : Mode
{
    public int bites;

    public override void Tick(Cat cat)
    {
        ticks++;
        if (cat.Away > 1.5f)
        {
            cat.Step(); // expect: PCS0903
            return;
        }
        cat.Bite();
        bites++;
        if (bites == 2)
        {
            cat.Scare(1);
            cat.Go(new Rest());
        }
    }
}
