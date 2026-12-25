using UnityEngine;
using UnityEngine.Events;

// A guard whose blows show. The port wraps the lines that reach Unity's objects where they stand in `View(() => ...)`,
// the lines that follow one another as one, a line under an `if` alone, a method's `=>`; a raise stays as it is: a C#
// event's (Lever, in `refused`), and a UnityEvent's, whose listeners the simulation's code may subscribe (`onFall`)
public class Guard : MonoBehaviour
{
    public int hp = 10;
    public int blows;
    public Animator animator;
    public AudioSource hitSound;
    public ParticleSystem sparks;
    public UnityEvent onFall;

    void Update()
    {
        blows += 1;
        // The blow lands
        animator.SetTrigger("Hit");
        hitSound.Play();
        hp -= 1;
        if (hp <= 0) sparks.Play();
        if (hp == 0) onFall?.Invoke();
        if (blows % 10 == 0)
        {
            hitSound.pitch = 1.5f;
            animator.speed = 1.5f;
        }
        if (blows == 3)
            Flash();
    }

    void Flash() => animator.SetTrigger("Flash");
}
