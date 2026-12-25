// A builder that buys what its blueprint says (`turretToBuild.cost`) and makes it from the blueprint's prefab
// (`turretToBuild.prefab`), then goes on to the blueprint's upgrade, until there is none or the money runs out.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Builder : SimulatedIdentity
{
    public TurretBlueprint turretToBuild;
    public List<TurretBlueprint> shop;
    public Dictionary<TurretBlueprint, int> owned = new Dictionary<TurretBlueprint, int>();
    public Deal deal;                   // A data class that names an asset: none here
    public int money = 300;
    public float cooldown = 1f;
    public int ticks, built, refunds, tags, range, high, priced, named, shots;

    [Simulate]
    void Build()
    {
        ticks++;
        if (!turretToBuild)
            return;
        if (!turretToBuild.Affordable(money))
        {
            turretToBuild = null;
            return;
        }
        money -= turretToBuild.cost;
        if (deal.blueprint == turretToBuild)
            money += deal.discount;
        turretToBuild.Place(this);
        cooldown = turretToBuild.Cooled(cooldown);
        refunds += turretToBuild.Refund;
        tags += turretToBuild.tags.Count;
        foreach (var stage in turretToBuild.stages)
            shots += stage.shots;
        range += (int)turretToBuild.coverage.range;
        priced += Prices.Price(turretToBuild, 1) + turretToBuild.Total;
        named += turretToBuild.name.Length;
        if (owned.ContainsKey(turretToBuild))
            owned[turretToBuild] += 1;
        else
            owned[turretToBuild] = 1;
        var next = turretToBuild.upgrade;
        turretToBuild = next;
    }

    // What the blueprint's Place calls: a method that makes an entity, which takes the World
    public void Make(TurretBlueprint blueprint)
    {
        Instantiate(blueprint.prefab);
        built++;
    }

    [Simulate]
    void Count()
    {
        high = 0;
        foreach (var each in shop)
            if (each != null && each.tier == Tier.High)
                high++;
    }

    // The player picks a blueprint: the command carries which
    [Command, WithOwnership]
    public void Pick(TurretBlueprint choice)
    {
        if (shop.Contains(choice))
            turretToBuild = choice;
    }
}
