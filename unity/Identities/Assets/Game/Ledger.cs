using System.Collections.Generic;
using UnityEngine;

namespace Identities
{
    // Plain C#, as a shop's HUD is: a MonoBehaviour that reads the builder every frame. `builder.turretToBuild` is the
    // asset the build baked the match's row from, so its name and cost are the asset's own; what a turret rises by
    // (Turret.Raised, a shown line) is heard here with the asset too; and the blueprint the pointer is over is written
    // into the builder's [Local] field, which the match is handed as the asset's row.
    public class Ledger : MonoBehaviour
    {
        public static readonly List<TurretBlueprint> Heard = new List<TurretBlueprint>();

        public Builder builder;
        public TurretBlueprint pointing;    // What the pointer is over, which a test sets
        public TurretBlueprint next;
        public string nextName = "";
        public int nextCost = -1;
        public int frames;

        public static void Hear(TurretBlueprint blueprint) => Heard.Add(blueprint);

        void Update()
        {
            if (builder == null)
                return;
            frames += 1;
            next = builder.turretToBuild;
            nextName = next != null ? next.name : "";
            nextCost = next != null ? next.cost : -1;
            builder.hovered = pointing;
        }
    }
}
