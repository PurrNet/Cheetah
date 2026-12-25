using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

// A class of the game's data that keeps code: each upgrade's effect, a lambda, kept with it in the list
public class Shop : SimulatedIdentity
{
    public class Upgrade
    {
        public string title;
        public int timesTaken;
        public Action<Hero> apply;
    }

    public Hero hero;
    public int picked;
    readonly List<Upgrade> upgrades = new List<Upgrade>();

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        float bonus = 20f;
        upgrades.Add(new Upgrade { title = "Vitality", apply = p => p.maxHealth += bonus });
        upgrades.Add(new Upgrade { title = "Swiftness", apply = p => p.speed *= 2f });
        upgrades.Add(new Upgrade { title = "Nothing" });
    }

    [Simulate] public void OnTick()
    {
        int number = picked % upgrades.Count;
        Upgrade upgrade = upgrades[number];
        upgrade.apply?.Invoke(hero); // expect: PCS0938
        upgrade.timesTaken++;
        picked++;
    }
}
