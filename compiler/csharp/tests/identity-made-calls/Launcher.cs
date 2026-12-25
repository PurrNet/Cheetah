using PurrNet.Cheetah;
using UnityEngine;

public class Launcher : SimulatedIdentity
{
    public GameObject shotPrefab;   // Dart
    public Unit unitPrefab;         // Footman
    public GameObject flarePrefab;  // Flare: nothing asks what its object is, so any prefab
    public int team = 2;
    public int ticks, hits;
    public Vector3 rally = new Vector3(5f, 0f, 0f);
    public bool rallying = true; // As the corpus's Barracks' rally point: what the Launcher knows
    public Unit last;

    [Simulate]
    void Run()
    {
        ticks++;
        if (ticks % 2 == 1)
            Shoot();
        if (ticks == 2 || ticks == 4)
            Train();
        if (ticks == 3)
            Instantiate(flarePrefab);
        if (ticks == 6 || ticks == 8)
            Keep();
    }

    // As the corpus's Turret: the new object asked for its Shot, which is tested
    void Shoot()
    {
        GameObject shotObject = Instantiate(shotPrefab, transform.position, transform.rotation);
        Shot shot = shotObject.GetComponent<Shot>();
        if (shot != null)
            shot.Seek(this, ticks);
    }

    // As the corpus's Barracks: a field set, then a call under a test of the Launcher's own, with an `else`, and a
    // call that moves it. The Unit is made on each side of the test: moving to the rally point at tick 2, held at 4
    void Train()
    {
        Unit unit = Instantiate(unitPrefab, transform.position, Quaternion.identity);
        unit.team = team;
        if (rallying)
            unit.MoveTo(rally);
        else
            unit.Hold(ticks);
        unit.Place(new Vector3(1f, 2f, 3f));
        rallying = false;
    }

    // ...and one kept, under a test with no `else`: moving at tick 6, as the prefab has it at 8
    void Keep()
    {
        Unit unit = Instantiate(unitPrefab, transform.position, Quaternion.identity);
        if (ticks < 7)
            unit.MoveTo(rally * 2f);
        last = unit;
    }
}
