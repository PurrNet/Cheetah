// A [ViewCall] method: a call of it from simulated code is a View, written once at the
// method and not at every call. `PlayHit(amount);` means `View(() => PlayHit(amount));`: the arguments are worked out
// at the line, the method runs on each machine at the end of the frame, once, and rollback doesn't play it again.
// Called on another simulated object it runs on that object; a static one is called from any simulated code.
using UnityEngine;
using PurrNet.Cheetah;

public enum Blow { Light, Heavy }

public partial class Knight : SimulatedIdentity
{
    public int hp = 10;
    public Knight rival;
    public Animator animator;
    public AudioSource hitSound;
    public DeathScreen deathScreen;                         // plain C#'s own, used by a [ViewCall]: no hint

    [ViewCall] void PlayHit(int amount, Blow blow = Blow.Light)
    {
        animator.SetTrigger(blow == Blow.Heavy ? "Stagger" : "Hit");
        hitSound.volume = amount * 0.1f;
        hitSound.Play();
    }

    [ViewCall] public void Cheer(float loud, Vector3 at) => AudioSource.PlayClipAtPoint(hitSound.clip, at, loud);

    [ViewCall, Verified] void PlayDeath()
    {
        animator.SetTrigger("Death");
        deathScreen.Open();
    }

    [ViewCall] protected virtual void Glow() => animator.SetBool("Glow", true);

    // An override's own default is what a call in the override's class leaves out (Paladin's 3), as C# binds it
    [ViewCall] protected virtual void Rally(int men = 1) => animator.SetInteger("Rally", men);

    [On<Damage>] void Hurt(Damage d)
    {
        hp -= d.amount;
        PlayHit(d.amount);                                  // on this knight, predicted
        if (d.amount > 2) PlayHit(blow: Blow.Heavy, amount: d.amount * 2);
        if (d.amount > 4) PlayHit(blow: Worse(), amount: Counted());   // worked out as written: Worse(), then Counted()
        if (rival != null) rival.Cheer(1, transform.position);       // on the other knight
        Banner.Flash(hp, Color.red);                        // a static one
        Glow();
        if (hp <= 0) PlayDeath();                           // only once the server confirmed it
    }

    // Simulated code with a side effect each, for the order a call's arguments are worked out in
    Blow Worse()
    {
        hp -= 1;
        return hp < 5 ? Blow.Heavy : Blow.Light;
    }

    int Counted()
    {
        hp *= 2;
        return hp;
    }

    [View] void Show()
    {
        if (hp < 3) PlayHit(0);                             // from view code it is a plain call, now
    }

    [On<Damage>, Local] void Heard(Damage d) => Banner.Flash(d.amount, Color.white);
}
