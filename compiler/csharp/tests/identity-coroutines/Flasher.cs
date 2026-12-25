// This machine's lines in `View(() => ...)` (../identity-view) and a raise of a C# event (a shown line:
// ../identity-shown) inside a coroutine, inside a method Invoke calls and inside a handler that waits. Each is sent
// where the simulation passes it, before a wait and after one, with the values as they are then, and the task goes
// on as it does without the line.

using System;
using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

namespace Arena
{
    public struct Struck : IEvent { public int damage; }

    public partial class Flasher : SimulatedIdentity
    {
        public int health = 10;
        public int age, flashes, flashedAt, laterAt, healedAt;
        public bool flashing;
        public Animator animator;
        public AudioSource sound;
        public Light glow;
        public event Action<int> Changed;

        [Simulate]
        void Update()
        {
            age += 1;
            if (age == 1)
            {
                StartCoroutine(Flash(3)); // expect: PCS0915
                Invoke("Later", 0.5f);
            }
            if (age == 2) entity.Send(new Struck { damage = 4 });
        }

        IEnumerator Flash(int times)
        {
            flashing = true;
            View(() => animator.SetTrigger("Hit"));
            for (int i = 0; i < times; i++)
            {
                flashes += 1;
                View(() => sound.Play());
                yield return new WaitForSeconds(0.2f);
                View(() => glow.intensity = flashes * 0.5f);
                Changed?.Invoke(flashes); // expect: PCS0920
            }
            View(() => animator.SetInteger("Flashes", times));
            flashing = false;
            flashedAt = age;
        }

        void Later()
        {
            laterAt = age;
            View(() => sound.Play());
        }

        [On<Struck>]
        async PurrTask OnStruck(Struck struck)
        {
            health -= struck.damage;
            View(() => animator.SetInteger("Health", health));
            await Wait.Ticks(3);
            health += 1;
            Changed?.Invoke(health); // expect: PCS0920
            healedAt = age;
        }
    }
}
