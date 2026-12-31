using PurrNet.Cheetah;
using UnityEngine;

public class Kitchen : SimulatedIdentity
{
    public Recipe recipe;
    public Spell spell;
    public Charm charm;
    public int count;

    [Simulate]
    void Cook()
    {
        // An asset is the build's, the same in every match: nothing changes it
        recipe.amount = 3; // expect: PCS0564
        recipe.amount++; // expect: PCS0564
        recipe.parts.Add(1); // expect: PCS0564
        recipe.parts[0] = 2; // expect: PCS0564
        recipe.stats.hp = 1; // expect: PCS0564
        recipe.Use();
        // What the build doesn't hold of it
        count += recipe.uses; // expect: PCS0566
        count += recipe.Spent; // expect: PCS0566
        count += recipe.waves.Length; // expect: PCS0566
        count += recipe.table.Count; // expect: PCS0566
        count += spell.power;
        count += charm.power;
    }

    [Simulate]
    void Make()
    {
        // ...nor is one made, loaded or copied while the game runs
        var made = ScriptableObject.CreateInstance<Recipe>(); // expect: PCS0560
        var found = Resources.Load<Recipe>("recipes/bread"); // expect: PCS0561
        var all = Resources.LoadAll<Recipe>("recipes"); // expect: PCS0562
        var copy = Instantiate(recipe); // expect: PCS0563
    }

    [Simulate]
    void Show()
    {
        // Unity's own object in the asset: a shown line reads it
        if (recipe.icon == null)
            count++; // expect: PCS0542
    }
}
