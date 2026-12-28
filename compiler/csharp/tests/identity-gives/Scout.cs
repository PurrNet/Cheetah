using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// Properties with a `get` alone that give an object, as a method does, and the script itself as one of the values an
// expression picks between
public class Scout : SimulatedIdentity
{
    public int hp = 10;
    public Scout near;
    public GameObject thing;
    public Transform place;
    public SimulatedIdentity any;
    public PurrRigidbody body;
    public List<Scout> all = new List<Scout>();
    public List<GameObject> things = new List<GameObject>();

    public Scout Near => near;
    public Scout First => all.Count > 0 ? all[0] : null;
    public Scout Me => this;
    public Scout Leader => near ?? this;
    public Scout Weakest => all.OrderBy(one => one.hp).FirstOrDefault();
    public GameObject Thing => thing;
    public GameObject Body => gameObject;
    public GameObject Picked
    {
        get
        {
            if (hp > 3 && things.Count > 0) return things[0];
            return null;
        }
    }
    public Transform Place => place;
    public SimulatedIdentity Any => any ?? this;
    public PurrRigidbody Weight => body;

    [Simulate]
    void Look()
    {
        near = First;
        if (Near != null) // expect: PCS0902
        {
            hp += Near.hp; // expect: PCS0902
            Near.Hit(1); // expect: PCS0906
            Near.hp = 3;
        }
        hp = Near?.hp ?? 0; // expect: PCS0902
        if (near != null && near.Near != null) hp++; // expect: PCS0902
        near = Weakest;
        Meet(Leader);
        all.Add(Me);
        thing = Thing;
        if (Picked != null) thing = Picked;
        things.Add(Body);
        if (Thing != null) hp += (int)Thing.transform.position.x;
        var held = Thing;
        if (held != null) hp++;
        if (Place != null) hp += (int)Place.position.y;
        any = Any;
        if (Weight != null) hp += (int)Weight.linearVelocity.x;
    }

    [Simulate]
    void Pick()
    {
        var one = near ?? this; // expect: PCS0902
        near = one;
        var two = hp > 2 ? this : near;
        near = two;
        near = hp switch { 0 => near, 1 => this, _ => null };
        var three = hp switch { 0 => near, _ => this };
        near = three;
        Meet(near ?? this); // expect: PCS0902
        any = hp > 3 ? this : any;
        var four = any ?? this;
        any = four;
        near = Self();
        near = Either();
    }

    Scout Self() => this;
    Scout Either() { return hp > 1 ? this : near; }

    void Meet(Scout who)
    {
        if (who != null) who.hp++; // expect: PCS0905
    }

    void Hit(int by) => hp -= by;
}
