using UnityEngine;

namespace Identities
{
    // Plain C#: a HUD that reads an Ogre's objects in its Update as it reads any field, and hears one an event hands it
    // (Ogre.cs; the Ogres scene)
    public class OgreHud : MonoBehaviour
    {
        public Ogre ogre;
        public string says;
        public int level, wants, shine, heard, found;

        void OnEnable() => ogre.Found += Show;

        void OnDisable() => ogre.Found -= Show;

        void Update()
        {
            says = ogre.temper?.Says();
            level = ogre.temper is Ogre.Angry angry ? angry.Level : 0;
            wants = ogre.temper is Ogre.Angry { wants: { } loot } ? loot.worth : 0;
            shine = ogre.held.Shine;
        }

        void Show(Loot loot)
        {
            heard++;
            found = loot.worth;
        }
    }
}
