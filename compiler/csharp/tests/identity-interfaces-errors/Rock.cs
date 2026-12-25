using PurrNet.Cheetah;

public class Rock : SimulatedIdentity, IHurt, IDefault, IExplicit, IAgain, IGeneric
{
    public int hp;

    public int Hp { get => hp; set => hp = value; }

    public void Hurt(int n, Tree by) => hp -= n;

    public void Run() { hp++; }

    void IExplicit.Go() { hp--; }

    public virtual void Again() { }

    public void Take<T>(T value) { }
}
