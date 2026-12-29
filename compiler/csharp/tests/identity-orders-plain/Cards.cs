// What Unity fills with a class of a hierarchy ([SerializeReference]) and only plain C# reads: an asset the simulation
// never names, a field of one it does, a MonoBehaviour's, a view's. None is the simulation's, so none is refused, and
// nothing of it is in the game (identity-orders-errors has what the simulation reads).

using System;
using System.Collections.Generic;
using UnityEngine;

public interface IEffect
{
    void Play();
}

[Serializable]
public class Burn : IEffect
{
    public int damage;

    public void Play() { }
}

[Serializable]
public class Freeze : IEffect
{
    public float seconds;

    public void Play() { }
}

[Serializable]
public class Page
{
    public string title;
    [SerializeReference] public IEffect effect;
}

// No simulated class names it
public class Album : ScriptableObject
{
    [SerializeReference] public IEffect effect;
    [SerializeReference] public List<IEffect> effects = new List<IEffect>();
    [SerializeReference] IEffect hidden;
    public Burn burn;
    public Page page;
    public List<Page> pages;

    public void Play() => hidden.Play();
}

// One the simulation reads the cost of
public class Card : ScriptableObject
{
    public int cost;
    [SerializeReference] public IEffect effect;
    [SerializeReference] public List<IEffect> effects = new List<IEffect>();
    public Freeze freeze;
    public Page page;
}
