using System;
using UnityEngine.UI;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public partial class Health : SimulatedIdentity
{
    public int health = 100;
    public int maxHealth = 100;
    public Animator animator;
    public AudioSource hitSound;
    public Image healthBar;
    public event Action<int, int> OnHealthChanged;

    // event(Hit hit) (mut Health health)
    [On<Hit>] void OnHit(Hit hit) => TakeDamage(hit.damage);

    void TakeDamage(int amount)
    {
        health -= amount;                                      // simulation
        View(() =>                                             // this machine's, once
        {
            animator.SetTrigger("Hit");
            hitSound.Play();
        });
        OnHealthChanged?.Invoke(health, maxHealth);            // raised, kept true from health and maxHealth // expect: PCS0921
        if (health <= 0)
            Destroy(gameObject);                               // simulation
    }

    [View] void Bar() => healthBar.fillAmount = health / (float)maxHealth;   // this machine's, every frame
}
