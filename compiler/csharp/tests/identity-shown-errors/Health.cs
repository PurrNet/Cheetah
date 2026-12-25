// The plan's example of a simulated class as a Unity developer writes one, whole, with what it shows written apart
// (identity-shown/Health.cs runs it). The line that makes the death effect is written both ways: `deathEffect` is the
// class's own GameObject and what Instantiate makes of it is asked nothing, so the Inspector decides (identity-either):
// a prefab of particles there is played once, handed the place (identity-effects), and one with a simulated class the
// entity it makes.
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
            Instantiate(deathEffect, transform.position, Quaternion.identity);   // shown, once, where the Inspector's prefab is an effect, handed the place // expect: PCS0924
            Destroy(gameObject);                               // simulation
        }
    }

    [View] void Bar() => healthBar.fillAmount = health / (float)maxHealth;  // this machine's, each frame
}
