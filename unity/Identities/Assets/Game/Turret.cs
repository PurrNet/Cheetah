using PurrNet.Cheetah;

namespace Identities
{
    // The root of the Gun and Cannon prefabs, each saved with the blueprint it is made by (TurretBlueprint.cs): to the
    // match the field is that asset's row, and to plain C# it is the asset. A turret made at level 0 rises to 1 on its
    // first tick, and says so with the blueprint it rose by: a shown line, which plain C# hears with the asset.
    public partial class Turret : SimulatedIdentity
    {
        public TurretBlueprint blueprint;
        public int level;

        public event System.Action<TurretBlueprint> Raised;

        // Plain C#: the ledger hears what each turret rises by
        void Awake() => Raised += Ledger.Hear;

        [Simulate]
        void Rise()
        {
            if (level > 0 || !blueprint)
                return;
            level = 1;
            Raised?.Invoke(blueprint);
        }
    }
}
