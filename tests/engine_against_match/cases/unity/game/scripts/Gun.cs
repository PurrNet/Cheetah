using PurrNet.Cheetah;
using UnityEngine;

// Fires bullets of a prefab, as its weapon says
public class Gun : SimulatedIdentity
{
    public Weapon weapon;
    public Shot prefab;
    public Transform muzzle;
    public int shots;
    public float wait;

    [Simulate]
    void FixedUpdate()
    {
        wait -= Match.deltaTime;
        if (wait > 0 || shots >= 6) return;
        wait = weapon.cooldown;
        Quaternion way = muzzle.rotation * Quaternion.Euler(0, weapon.spread[shots % weapon.spread.Length], 0);
        Shot shot = Instantiate(prefab, muzzle.position, way);
        shot.damage = weapon.damage;
        shot.GetComponent<PurrRigidbody>().linearVelocity = way * Vector3.forward * weapon.speed;
        Destroy(shot.gameObject, 1);
        shots++;
    }
}
