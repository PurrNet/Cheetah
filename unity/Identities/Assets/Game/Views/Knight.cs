// What is simulated and what is shown, apart: the
// simulation in an [On], and what this machine shows written apart, in an [On, Local] that hears the event and a
// [View] that runs every frame. Neither is lowered: Unity's runner calls them as plain C# on the object, so they reach
// Unity's own Animator, AudioSource and GameObject. The Views scene (Assets/Editor/ViewsSetup.cs) has one, with the
// Animator controller whose "Hit" trigger nothing takes; Assets/Tests/Play/ViewsTests.cs strikes it.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Views
{
    public struct Damage : IEvent
    {
        public int amount;
    }

    public class Knight : SimulatedIdentity
    {
        public int hp = 10;
        public Animator animator;
        public AudioSource hitSound;
        public GameObject gameOverPanel;

        [On<Damage>] void Hurt(Damage d) { hp -= d.amount; }               // simulation, nothing else

        [On<Damage>, Local] void ShowHurt(Damage d)                        // this machine, when it hears the event
        {
            animator.SetTrigger("Hit");
            hitSound.Play();
        }

        [View] void Show() { gameOverPanel.SetActive(hp <= 0); }   // this machine, every frame, from state

        // What the test strikes it with
        [Command]
        public void Strike(int amount, [Sender] PlayerID sender = default) => entity.Send(new Damage { amount = amount });
    }
}
