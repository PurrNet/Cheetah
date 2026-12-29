using System.Collections.Generic;
using Game.Helpers;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// An extension method of the game's changes and reads what it is called on as the static method it is does: another
// object, this one, a list, an object of the game's own class, a struct by `ref`.
public sealed class Weapon : SimulatedIdentity
{
    public Ship ship;
    public int shots, worth;
    public List<int> mine = new List<int>();
    public Cargo cargo = new Cargo();
    public Place place;

    [Simulate]
    void Own()
    {
        this.Shoot();
        mine.Fill(shots.Doubled().Plus(shots.Plus(1)));
        cargo.Load(1, 2);
        place.Move(3);
    }

    [Simulate]
    void Others()
    {
        if (ship == null) return;
        ship.Credit(2); // expect: PCS0905
        ship
            .Twice();
        if (ship.race != null) ship.Skip(ship.race);
        ship.scores.Fill(4);
        ship.cargo.Load(5);
        worth = ship.Worth(1);
        Tools.Credit(ship, 3);
    }

    [Simulate]
    void Maybe()
    {
        if (shots > 3) ship?.Credit(1); // expect: PCS0905
        else ship?.Twice();
    }

    [Simulate]
    void Each()
    {
        foreach (var each in FindAll<Ship>()) each.Credit(1); // expect: PCS0905
    }
}
