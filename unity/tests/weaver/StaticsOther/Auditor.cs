// A plain script of another assembly than the class whose statics it reads: what it reads of them is said to the
// runtime as this assembly loads, since Bank's own assembly was woven without knowing of it.

using Kept;
using UnityEngine;

namespace KeptElsewhere
{
    public class Auditor : MonoBehaviour
    {
        public int unread, money, mine;
        public float bonus;
        public Bank instance;

        void Update()
        {
            unread = Bank.Unread;      // No plain code of Bank's own assembly reads it
            money = Bank.Money;        // ...and its own reads this one too
            bonus = Bank.Rates.bonus;  // A struct's value
            mine = Bank.Mine;          // No static of the match
            instance = Bank.Instance;  // Plain C#'s own
        }

        // What plain C# isn't shown, said in this assembly too
        public int Lacking() => Bank.Odds.Count;
    }
}
