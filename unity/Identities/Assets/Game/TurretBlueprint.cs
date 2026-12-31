// A game's numbers kept in a ScriptableObject, as a Unity developer keeps them: each asset of this class is a row of
// the build's data, which the match names, and so is each asset of a class that extends it: Missile is a RocketBlueprint.
// The Basic and Missile assets, the Gun and Cannon prefabs they make and the Workshop scene are made by Assets/Editor/WorkshopSetup.cs and
// played by Assets/Tests/Play/WorkshopTests.cs; Builder.cs buys and makes turrets by them, and Ledger.cs is the plain
// script that reads them back.

using UnityEngine;

namespace Identities
{
    [CreateAssetMenu(menuName = "Identities/Turret Blueprint", fileName = "Blueprint")]
    public class TurretBlueprint : ScriptableObject
    {
        public int cost = 100;
        public GameObject prefab;           // What a turret bought by this blueprint is made from
        public TurretBlueprint upgrade;     // The blueprint built after this one, or none
        public int[] upgradeCosts;

        // A property of the asset, which the simulation calls as a function of its row
        public virtual int Total
        {
            get
            {
                int sum = cost;
                foreach (var step in upgradeCosts)
                    sum += step;
                return sum;
            }
        }
    }
}
