using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Plain C# of the barracks, in the game's own assembly: what its Update read of the Medic through the Medic's own
    // class (its Soldier's fields are the Soldier component's), and what it asked of the objects by the class above
    // and by the interface, kept for the tests to read (BarracksTests.cs reads the same from another assembly).
    public class Roster : MonoBehaviour
    {
        public Medic medic;         // Set in the Inspector
        public Sergeant sergeant;
        public GameObject barrel;
        public int updates;

        // What Update read
        public int health, drills, hits, healed;
        public Soldier medicAsSoldier;     // The Medic's object's GetComponent<Soldier>(): the Medic
        public Medic medicAsMedic;
        public IHittable barrelAsHittable; // The barrel's object's GetComponent<IHittable>(): the Barrel
        public bool gotHittable;           // ...and TryGetComponent's answer
        public bool medicHittable;         // HasComponent<IHittable>() of the Medic
        public bool barrelSoldier;         // HasComponent<Soldier>() of the Barrel
        public int markLeft = -1;          // Left of the sergeant's mark, through the interface: the Barrel's hp
        public int patientLeft = -1;       // ...and of its patient: the Medic's health
        public Soldier squad;              // The sergeant's Soldier reference: the Medic

        void Update()
        {
            updates += 1;
            if (medic == null || sergeant == null || barrel == null) return;
            health = medic.health;
            drills = medic.drills;
            hits = medic.hits;
            healed = medic.healed;
            medicAsSoldier = medic.GetComponent<Soldier>();
            medicAsMedic = medic.gameObject.GetComponent<Medic>();
            barrelAsHittable = barrel.GetComponent<IHittable>();
            gotHittable = barrel.TryGetComponent(out IHittable _);
            medicHittable = medic.HasComponent<IHittable>();
            barrelSoldier = barrel.GetComponent<Barrel>().HasComponent<Soldier>();
            markLeft = sergeant.mark != null ? sergeant.mark.Left : -1;
            patientLeft = sergeant.patient != null ? sergeant.patient.Left : -1;
            squad = sergeant.squad;
        }
    }
}
