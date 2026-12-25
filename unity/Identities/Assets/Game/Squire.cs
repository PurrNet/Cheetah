using UnityEngine;

namespace Identities
{
    // Plain C# beside an Armor, as a game's view code is: what its Update read through the Armor's properties, kept
    // for the tests to read, and the property over a [Local] field it sets.
    public class Squire : MonoBehaviour
    {
        public int updates;
        public bool broken;
        public int plates = -1;
        public string label;
        public int shown;

        Armor armor;

        void Awake()
        {
            armor = GetComponent<Armor>();
        }

        void Update()
        {
            updates++;
            broken = armor.Broken;
            var now = armor.Plates;
            // Text is made only when what it says changed: a frame that changes nothing makes nothing
            if (now != plates) label = armor.Label;
            plates = now;
            armor.Shown = plates + 1;
            shown = armor.Shown;
        }
    }
}
