// Views written inline:
// this machine's lines where the cause is, in a lambda named View. The first plays on this machine as the tick first
// runs here, once; the second only once the server confirmed the tick. And the same written once at a method, a
// [ViewCall]: a call of it from simulated code is a View. `Flinch` runs on this Brawler,
// `Fall` only once the server confirmed the tick, and `Ringside.Bell` is a static one, which no object plays. The
// Views scene has one Brawler (Assets/Editor/ViewsSetup.cs), and Assets/Tests/Play/ViewsTests.cs strikes it.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Views
{
    public enum Blow { Light, Heavy }

    // What the Brawler's [ViewCall]s did on this machine, which the test reads; and a static [ViewCall] of its own
    public static partial class Ringside
    {
        public static int flinches, flinched, falls, bells, rung;
        public static Blow blow;
        public static Brawler last;
        public static string said = "", cried = "", words = "";

        [ViewCall] public static void Bell(int hp, string says = "ding")
        {
            bells++;
            rung = hp;
            said = says;
        }
    }

    public partial class Brawler : SimulatedIdentity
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
            string cry = "struck for " + d.amount;                          // text, handed as this line has it
            View(() => Ringside.cried = cry);
            Flinch(d.amount, d.amount > 2 ? Blow.Heavy : Blow.Light, cry);  // a [ViewCall]: the same, written at the method
            if (d.amount > 2) Ringside.Bell(hp, "hp " + hp);                // a static one
            else Ringside.Bell(hp);                                         // ...its text left to the default
            if (hp <= 0) Fall();                                            // [ViewCall, Verified]
        }

        [ViewCall] void Flinch(int amount, Blow blow, string cry)
        {
            Ringside.words = cry;
            Ringside.flinches++;
            Ringside.flinched = amount;
            Ringside.blow = blow;
            Ringside.last = this;
        }

        [ViewCall, Verified] void Fall() => Ringside.falls++;

        // What the test strikes it with
        [Command]
        public void Strike(int amount, [Sender] PlayerID sender = default) => entity.Send(new Damage { amount = amount });
    }
}
