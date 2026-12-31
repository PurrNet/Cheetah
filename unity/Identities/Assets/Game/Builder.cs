using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Buys a turret for each order, with what its blueprint says it costs (`turretToBuild.cost`), makes it from the
    // blueprint's prefab (`turretToBuild.prefab`), and goes on to the blueprint's upgrade, until there is none or the
    // money runs out. Plain C# orders, picks a blueprint by its asset, and says which blueprint the pointer is over.
    public class Builder : SimulatedIdentity
    {
        public TurretBlueprint turretToBuild;
        public List<TurretBlueprint> shop;
        public int money = 400;
        public int orders;
        public int built;
        public int ticks;
        public int priced;                  // What the blueprint to build costs with its upgrades, as the match reads it
        public RocketBlueprint rocket;      // The blueprint to build, where it is a rocket's
        public int warhead;
        [Local] public TurretBlueprint hovered;
        [Local] public int hoveredCost;     // The hovered blueprint's cost, as the match's view of it reads it

        [Simulate]
        void Build()
        {
            ticks += 1;
            priced = turretToBuild ? turretToBuild.Total : 0;
            rocket = turretToBuild as RocketBlueprint;
            warhead = turretToBuild is RocketBlueprint armed ? armed.warhead : 0;
            if (orders == 0 || !turretToBuild)
                return;
            orders -= 1;
            if (money < turretToBuild.cost)
            {
                turretToBuild = null;
                return;
            }
            money -= turretToBuild.cost;
            Instantiate(turretToBuild.prefab, new Vector3(built * 2, 0, 5), Quaternion.identity);
            built += 1;
            turretToBuild = turretToBuild.upgrade;
        }

        [View]
        void Show()
        {
            hoveredCost = hovered ? hovered.cost : 0;
        }

        [Command]
        public void Order(int count, [Sender] PlayerID sender = default)
        {
            orders += count;
        }

        // The command carries which asset, as its row
        [Command]
        public void Pick(TurretBlueprint choice, [Sender] PlayerID sender = default)
        {
            if (shop.Contains(choice))
                turretToBuild = choice;
        }
    }
}
