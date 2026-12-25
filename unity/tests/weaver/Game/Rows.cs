// The fixture's ScriptableObjects: a class of the
// game's own deriving from ScriptableObject is a data type whose assets are its rows, and a field of a simulated class
// typed by one holds a row's number. To plain C# it is the asset: a fill hands it the asset the build baked the row
// from, and a write of a [Local] field and a command's value send the asset's row.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Fixture
{
    public class Blueprint : ScriptableObject
    {
        public int cost;
        public Blueprint upgrade;
    }

    public struct Deal
    {
        public Blueprint blueprint;
        public int discount;
    }

    public class Tower : SimulatedIdentity
    {
        public Blueprint blueprint;
        public List<Blueprint> owned;
        public Deal deal;
        public int bought;
        public AnimationCurve ramp;     // The Inspector's keys, which the match never changes
        [Local] public Blueprint hovered;
        [Local] public int price;
        [field: Local] public int Shine { get; set; } // An auto-property's field: its setter, the compiler's, writes it

        // Plain C#: what the tower is made from, the assets of a list and of a struct, each read as an asset, and the
        // [Local] field written with an asset; and its curve, the object Unity made of its keys, the match's too
        void Update()
        {
            price = blueprint != null ? blueprint.cost : 0;
            if (ramp != null) price += (int)ramp.Evaluate(1);
            if (owned != null)
            {
                foreach (var one in owned)
                {
                    if (one != null) price += one.cost;
                }
            }
            price -= deal.discount;
            hovered = deal.blueprint != null ? deal.blueprint.upgrade : null;
            Shine = 1;
        }

        // An asset as a command's value: its row is sent
        [Command]
        public void Buy(Blueprint chosen, int count, [Sender] PlayerID sender = default)
        {
            bought += count;
        }
    }
}
