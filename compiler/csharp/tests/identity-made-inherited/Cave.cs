using PurrNet.Cheetah;
using UnityEngine;

public class Cave : SimulatedIdentity
{
    public Ogre ogrePrefab;       // Brute
    public Monster monsterPrefab; // Brute too: its class is under the field's
    public int ticks, seen;

    [Simulate]
    void Dig()
    {
        ticks++;
        if (ticks == 1) SetField();
        if (ticks == 2) CallThatSets();
        if (ticks == 3) CallThatChanges();
        if (ticks == 4) CallOverridden();
        if (ticks == 5) ThroughTheClassAbove();
        if (ticks == 6) Instantiate(ogrePrefab).wave = 6; // expect: PCS0906
        if (ticks == 7) FromCode();
        if (ticks == 8) FromCodeThroughTheClassAbove();
    }

    void SetField()
    {
        var ogre = Instantiate(ogrePrefab, transform.position, Quaternion.identity);
        ogre.rage = 7;
        ogre.wave = 2;
        seen = Seen(ogre);
    }

    void CallThatSets()
    {
        var ogre = Instantiate(ogrePrefab, transform.position, Quaternion.identity);
        ogre.Begin(3);
        seen = Seen(ogre);
    }

    void CallThatChanges()
    {
        var ogre = Instantiate(ogrePrefab, transform.position, Quaternion.identity);
        ogre.Roar();
        seen = Seen(ogre);
    }

    void CallOverridden()
    {
        var ogre = Instantiate(ogrePrefab, transform.position, Quaternion.identity);
        ogre.Attack();
        seen = Seen(ogre);
    }

    void ThroughTheClassAbove()
    {
        var monster = Instantiate(monsterPrefab, transform.position, Quaternion.identity);
        monster.wave = 4;
        monster.Roar(); // expect: PCS0906
        monster.Attack();
        seen = Seen(monster);
    }

    void FromCode()
    {
        var ogre = Match.Spawn(new Ogre { rage = 1, hits = 3, wave = 1 }).GetComponent<Ogre>();
        ogre.wave = 5;
        ogre.Attack();
        seen = Seen(ogre);
    }

    void FromCodeThroughTheClassAbove()
    {
        var monster = Match.Spawn(new Ogre { hits = 3 }).GetComponent<Monster>();
        monster.Begin(6);
        monster.Attack();
        seen = Seen(monster);
    }

    static int Seen(Monster of) => of.wave * 100 + of.roars * 10 + of.hits;
}
