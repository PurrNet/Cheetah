using UnityEngine;

// A ScriptableObject's method handed one, beside its own row (`self`): none here, the fixture's build has no assets
public class Recipe : ScriptableObject
{
    public int cost = 2;

    public void Consume(Bag bag) => bag.Remove(cost);
}
