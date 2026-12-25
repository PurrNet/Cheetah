using PurrNet.Cheetah;

// Changes the fields of the Tree it is handed, which a call through IHurt hands as the entity
public class Tree : SimulatedIdentity, IHurt
{
    public int bark;

    public int Hp { get => bark; set => bark = value; }

    public void Hurt(int n, Tree by)
    {
        bark -= n;
        by.bark += 1;
    }
}
