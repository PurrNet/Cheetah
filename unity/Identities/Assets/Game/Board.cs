using UnityEngine;

namespace Identities
{
    // Plain C#, as a HUD is: a MonoBehaviour that reads the market every frame. `Market.Instance` is C#'s own static,
    // which the market's `Awake` sets on this machine, and its fields are the match's, shown as each frame has them.
    // `Market.Sold`, `Market.Newest` and `Market.Sales` are statics the simulation keeps for the match, read here as
    // they are written: the package stores the match's value into each before any Update. `shown` is the same number
    // by the longer way, a [Local] field the market's [View] method copies it into.
    public class Board : MonoBehaviour
    {
        public int total;
        public int sold;        // Market.Sold
        public int shown;       // ...and the [View] method's copy of it
        public int newest;      // The number of the stall the market last made, 0 before it made one
        public int sales;       // How many prices the market sold at
        public int lastSale;    // ...and the last of them
        public int frames;

        void Update()
        {
            if (Market.Instance == null) return;
            frames += 1;
            total = Market.Instance.total;
            shown = Market.Instance.shown;
            sold = Market.Sold;
            newest = Market.Newest != null ? Market.Newest.number : 0;
            sales = Market.Sales.Count;
            lastSale = sales > 0 ? Market.Sales[sales - 1] : 0;
        }
    }
}
