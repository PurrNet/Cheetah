// ScriptableObjects as the build's data: each class is a `data`
// type and each asset a row, which rows.purr holds as Unity's bake writes them. The simulation reads an asset's
// saved fields, calls its methods and properties as functions of the row, and keeps a field typed by one as the row
// it names. compiler/tests/e2e/identity_assets_run_test.c ticks what this lowers to.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Blueprints", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public enum Tier { Low, High }

[System.Serializable]
public struct Coverage
{
    public float range;
    public int targets;
}

// A class of the game's own data, kept as a value (Lowerer.Data.cs): a row holds a list of them
[System.Serializable]
public class Stage
{
    public int shots;
    public float delay;
}

// ...and one that names an asset, which it holds as any value: the row it names
[System.Serializable]
public class Deal
{
    public TurretBlueprint blueprint;
    public int discount;
}

// What the Inspector shows and where the asset is made from change nothing the build holds
[CreateAssetMenu(menuName = "Turrets/Blueprint", fileName = "Blueprint")]
public partial class TurretBlueprint : ScriptableObject
{
    [Header("Price"), Tooltip("What the turret costs")]
    [Range(0, 1000)] public int cost = 100;
    public GameObject prefab;           // A prefab of the row's, which Instantiate makes an entity from
    public Tier tier;
    public Coverage coverage;
    public int[] upgradeCosts;          // A list in the row
    public Stage[] stages;              // A list of the game's data class
    public List<string> tags;
    public TurretBlueprint upgrade;     // Another asset, or none
    public Sprite icon;                 // Unity's own: no row holds it, and a shown line reads it
    [SerializeField, HideInInspector] int refund = 25; // Saved, though private and hidden
    public int? bonus;                  // Unity saves no int?: every asset has what the initializer says, here nothing
    public int? most = 40;
    [System.NonSerialized] public int bought; // Not saved: no row has it, and plain C# alone uses it

    public int Refund => refund;

    public int Total
    {
        get
        {
            int sum = cost;
            foreach (var step in upgradeCosts)
                sum += step;
            int raised = 0;
            if (sum > cost) raised = sum - cost;
            Priced(raised);
            return sum;
        }
    }

    partial void Priced(int raised); // It has no body, so C# leaves out its calls

    public int CostAt(int level) => level < upgradeCosts.Length ? cost + upgradeCosts[level] : Total;

    public bool Affordable(int money) => this != null && money >= CostAt(0);

    // Methods of the row's that need what a method is handed with no parameter written, passed where each is called:
    // the tick's clock, and the World, where the builder it is handed makes the turret
    public float Cooled(float left) => Mathf.Max(0f, left - Match.deltaTime);

    public void Place(Builder builder) => builder.Make(this);
}

public static class Prices
{
    public static int Price(TurretBlueprint blueprint, int level) => blueprint ? blueprint.CostAt(level) : 0;
}
