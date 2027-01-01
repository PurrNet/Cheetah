// C# of a game that hears the events of its .purr files, whose structs Purr has already: nothing is written of them, as
// every one of them is told to all the machines. Of its own event it is (Rang).
using UnityEngine;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Authoring.Duel;

public class Hud : MonoBehaviour
{
    public int damage, rounds, rings;

    void OnEnable()
    {
        PurrEvents.Subscribe<Hit>(Flash);
        PurrEvents.Subscribe<RoundOver>(Over, verified: true);
        PurrEvents.Subscribe<Rang>(Ring);
    }

    void OnDisable()
    {
        PurrEvents.Unsubscribe<Hit>(Flash);
        PurrEvents.Unsubscribe<RoundOver>(Over, verified: true);
        PurrEvents.Unsubscribe<Rang>(Ring);
    }

    void Flash(Hit hit) => damage += hit.damage;
    void Over(RoundOver round) => rounds = round.number;
    void Ring(Rang rang) => rings = rang.times;
}
