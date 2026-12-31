using UnityEngine;

namespace Identities
{
    // A blueprint with more to it: a field that holds a TurretBlueprint may hold one of these, and the match runs its own Total.
    // Missile is one
    [CreateAssetMenu(menuName = "Identities/Rocket Blueprint", fileName = "Rocket")]
    public class RocketBlueprint : TurretBlueprint
    {
        public int warhead = 30;

        public override int Total => base.Total + warhead;
    }
}
