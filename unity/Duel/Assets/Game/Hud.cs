using PurrNet.Cheetah;
using PurrNet.Cheetah.Authoring.Duel;
using UnityEngine;

// What a match written in .purr shows and is told through: its component is dragged into the field in the Inspector
public class Hud : MonoBehaviour
{
    public Player target;
    public int flashes, damage, rounds, verified;

    void OnEnable()
    {
        target.Subscribe<Hit>(Flash);
        PurrEvents.Subscribe<RoundOver>(Banner);
        PurrEvents.Subscribe<RoundOver>(Confirmed, verified: true);
    }

    void OnDisable()
    {
        target.Unsubscribe<Hit>(Flash);
        PurrEvents.Unsubscribe<RoundOver>(Banner);
        PurrEvents.Unsubscribe<RoundOver>(Confirmed, verified: true);
    }

    void Flash(Hit hit)
    {
        flashes += 1;
        damage += hit.damage;
    }

    void Banner(RoundOver round) => rounds = round.number;

    void Confirmed(RoundOver round) => verified = round.number;

    public void Potion() => target.Heal(20);

    public void Again() => Duel.Restart();
}
