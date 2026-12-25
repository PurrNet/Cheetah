// Views and raises, played in Unity: a simulated class written as a Unity
// developer writes one, with Views that reach Unity's own Animator and AudioSource and call plain C#, a `[View]` of
// the bar, and a C# event raised. The lowering takes the Views and the raise out of the simulation; the package's
// generator writes them back in a part of the class, which is why it is `partial`; the runner plays them. The tests
// (Assets/Tests/Play/ShownTests.cs) find the lines below by their text, so one that moves is still found.

using System;
using System.Collections;
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

namespace Shown
{
    public struct Hit : IEvent
    {
        public int damage;
    }

    // The plan's example, with what it shows written apart: its death effect is Unity's
    // Instantiate of a prefab with no simulated class, an effect, in a View handed the place the simulation has the
    // entity at.
    public partial class Health : SimulatedIdentity
    {
        public int health = 100;
        public int maxHealth = 100;
        public Animator animator;
        public AudioSource hitSound;
        public Image healthBar;
        public ParticleSystem deathEffect;
        public event Action<int, int> OnHealthChanged;

        [On<Hit>] void OnHit(Hit hit) => TakeDamage(hit.damage);

        void TakeDamage(int amount)
        {
            health -= amount;
            View(() =>
            {
                animator.SetTrigger("Hit");
                hitSound.Play();
            });
            OnHealthChanged?.Invoke(health, maxHealth);
            if (health <= 0)
            {
                View(() => Instantiate(deathEffect, transform.position, Quaternion.identity));
                Destroy(gameObject);
            }
        }

        // The bar, this machine's each frame: plain C#, which reads the entity's health as the frame has it
        [View] void Bar() => healthBar.fillAmount = health / (float)maxHealth;

        // What a test hits it with
        [Command]
        public void Strike(int damage, [Sender] PlayerID sender = default) => entity.Send(new Hit { damage = damage });

        // A fuse: a coroutine, Unity's own way to wait, with a View as it is lit and one when its wait ends, which
        // is where Unity code most often has a sound or an effect. Each View is handed which fuse it is (a local
        // the coroutine keeps across its wait), what the simulation has as its line runs and the tick's time. The
        // wait is the match's time: the second View is played in the frame that first shows the
        // tick the wait ends in, with the health a hit left meanwhile; a fuse lit while another burns is a
        // coroutine of its own; and one whose object dies while it waits plays nothing more (ShownTests.cs).
        public int lit, burnt;

        [Command]
        public void Light(float seconds, [Sender] PlayerID sender = default) => StartCoroutine(Burn(seconds));

        IEnumerator Burn(float seconds)
        {
            lit += 1;
            var fuse = lit;
            View(() => Dial.Fuse(fuse, 0, health, Match.time));
            yield return new WaitForSeconds(seconds);
            burnt += 1;
            View(() => Dial.Fuse(fuse, burnt, health, Match.time));
        }
    }

    // Plain C#, for the tests and the match's record to read: the death effects Unity made of the Burst prefab, each a
    // ParticleSystem named as Unity names a copy, in the order of their places (the same on every run)
    public static class Effects
    {
        public static List<ParticleSystem> Made()
        {
            var made = new List<ParticleSystem>();
            foreach (var each in SceneObjects.All<ParticleSystem>())
                if (each.name == "Burst(Clone)") made.Add(each);
            made.Sort((a, b) =>
            {
                Vector3 p = a.transform.position, q = b.transform.position;
                return p.x != q.x ? p.x.CompareTo(q.x) : p.y != q.y ? p.y.CompareTo(q.y) : p.z.CompareTo(q.z);
            });
            return made;
        }
    }
}
