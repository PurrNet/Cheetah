// The plan's example of a simulated class as a Unity developer writes one, with what it shows written apart: the
// lines that play once in a View, the bar this machine's own `[View]`, and the C# event raised as it was written. One
// line of the plan's is left out here, `Instantiate(deathEffect, transform.position, Quaternion.identity);`, which is
// the simulation's Spawn of a prefab (identity-prefabs) and an effect's until effect prefabs are built, which the bake
// refuses (identity-shown-errors/Health.cs has the example whole).
using System;
using UnityEngine;
using UnityEngine.UI;
using PurrNet.Cheetah;

public struct Hit : IEvent { public int damage; }

public partial class Health : SimulatedIdentity      // `partial`, for the View's part (decision 2)
{
    public int health = 100;
    public int maxHealth = 100;
    public Animator animator;
    public AudioSource hitSound;
    public Image healthBar;
    public GameObject deathEffect;
    public event Action<int, int> OnHealthChanged;

    [On<Hit>] void OnHit(Hit hit) => TakeDamage(hit.damage);

    void TakeDamage(int amount)
    {
        health -= amount;                                      // simulation
        View(() =>                                             // shown, once
        {
            animator.SetTrigger("Hit");
            hitSound.Play();
        });
        OnHealthChanged?.Invoke(health, maxHealth);            // shown, kept true from health and maxHealth // expect: PCS0921
        if (health <= 0)
        {
            Destroy(gameObject);                               // simulation
        }
    }

    [View] void Bar() => healthBar.fillAmount = health / (float)maxHealth;  // this machine's, each frame
}
