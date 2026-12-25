using PurrNet.Cheetah;

public partial class Hurt : SimulatedIdentity { public int amount; }

public partial class Fighter : SimulatedIdentity { public int hp; }

public partial class Hurtbox : SimulatedIdentity
{
    public Fighter fighter;

    [Simulate] void Tick() { if (fighter.GetComponent<Hurt>() != null) fighter.hp -= 1; }
}
