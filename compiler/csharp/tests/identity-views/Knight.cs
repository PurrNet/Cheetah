// What is simulated and what is shown, apart: the simulation in an [On<T>], and what
// this machine shows written apart, in an [On<T>, Local] that hears the event and a [View] that runs every frame. Neither
// is lowered: Unity's runner calls them as plain C# on the object (the identities' `views`), so they reach Unity's
// objects. A [Local] field is this machine's, which plain Update reads.
using UnityEngine;
using PurrNet.Cheetah;

public class Knight : SimulatedIdentity
{
    public int hp = 10;
    public Animator animator;
    public AudioSource hitSound;
    public GameObject gameOverPanel;
    public Renderer renderer;

    [On<Damage>] void Hurt(Damage d) { hp -= d.amount; }               // simulation, nothing else

    [On<Damage>, Local] void ShowHurt(Damage d)                        // this machine, when it hears the event
    {
        animator.SetTrigger("Hit");
        hitSound.Play();
    }

    [View] void Show() { gameOverPanel.SetActive(hp <= 0); }   // this machine, every frame, from state

    // ...and from what the server confirmed: called where the confirmed world has the knight's Banner
    [View] void Steady([Verified] in Banner banner, [Verified] Session session) { renderer.enabled = banner.hue > 0; }

    [Local] public Color tint;                                 // a field the match never sees: a [View] or an [On<T>, Local] may write it
    void Update() { renderer.material.color = tint; }          // plain Unity reads the class's fields, as before
}
