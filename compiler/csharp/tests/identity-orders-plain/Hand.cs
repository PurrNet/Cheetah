using System;
using PurrNet.Cheetah;
using UnityEngine;

public class Hand : SimulatedIdentity
{
    public Card card;
    public int spent;
    // A view's alone
    [Local, SerializeReference] public IEffect shown;
    [SerializeReference] public IEffect heard;
    [field: SerializeReference] public IEffect Seen { get; set; }
    // The simulation's, made in code
    [NonSerialized, SerializeReference] public IEffect drawn;

    [Simulate]
    void Pay()
    {
        spent += card.cost;
        if (drawn == null)
            drawn = new Burn { damage = spent };
    }

    void Update()
    {
        shown?.Play();
        heard?.Play();
        Seen?.Play();
        card.effect?.Play();
    }
}
