using PurrNet.Cheetah;

public class User : SimulatedIdentity
{
    public IHurt hurt;
    public IDefault twice;
    public IExplicit go;
    public IAgain again;
    public IGeneric generic;
    public Rock rock;
    public Tree tree;

    [Simulate]
    void Tick()
    {
        hurt.Hp = 3; // expect: PCS0522
        hurt.Hurt(1, tree); // expect: PCS0522
        twice.Twice(); // expect: PCS0522
        go.Go(); // expect: PCS0522
        again.Again(); // expect: PCS0522
        generic.Take(1); // expect: PCS0522
        var mine = GetComponent<IHurt>(); // expect: PCS0504
        if (rock.Previous().GetComponent<IHurt>() != null) // expect: PCS0528
            rock.AddComponent<Tree>(); // expect: PCS0505
    }
}
