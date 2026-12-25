// Views written inline: this machine's lines where
// the cause is, in a lambda named View. The first is played on each machine as the tick first runs there, the second
// only once the server confirmed the tick. (The harness makes no GameObject for a MonoBehaviour of the game's: what it
// hears of `Open` is its `gameObject` missing, at its line.) What a View's lambda runs is this machine's plain C#:
// `Open` turning an object on doesn't make the game one that turns objects, and the Purr has no `Enabling`, no
// `Unawoken` and no turn copy of Medic's `OnSpawned`.
using UnityEngine;
using PurrNet.Cheetah;

public class DeathScreen : MonoBehaviour
{
    public void Open() => gameObject.SetActive(true);
}

public partial class Fighter : SimulatedIdentity
{
    public int hp = 10;
    public Animator animator;
    public AudioSource hitSound;
    public DeathScreen deathScreen;

    [On<Damage>] void Hurt(Damage d)
    {
        hp -= d.amount;
        View(() => { animator.SetTrigger("Hit"); hitSound.Play(); });   // this machine, after the tick, once; predicted
        if (hp <= 0) View(verified: true, () => deathScreen.Open());    // only once the server confirmed it
    }
}
