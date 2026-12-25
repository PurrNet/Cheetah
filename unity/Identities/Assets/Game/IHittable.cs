namespace Identities
{
    // What a sergeant's shots hit (Sergeant.cs): a Soldier, and so a Medic, whose override is the one that runs, and a
    // Barrel. A field of it names an entity of any of them, set in the Inspector (Barracks.unity, made by
    // Assets/Editor/BarracksSetup.cs and played by Assets/Tests/Play/BarracksTests.cs).
    public interface IHittable
    {
        void Hit(int by);
        int Left { get; }
    }
}
