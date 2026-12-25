using PurrNet.Cheetah;

public partial class Turret : SimulatedIdentity
{
    public TurretBlueprint blueprint;
    public int level;

    // Plain C# that hears what the turret was made from and what it becomes next: a shown line is handed the
    // assets, each carried as its row
    public event System.Action<TurretBlueprint> Raised;
    public event System.Action<TurretBlueprint, int> Upgradable;

    [Simulate]
    void Rise()
    {
        if (level > 0 || !blueprint)
            return;
        level = 1;
        var next = blueprint.upgrade;
        Raised?.Invoke(blueprint); // expect: PCS0920
        Upgradable?.Invoke(next, level); // expect: PCS0920
    }
}
