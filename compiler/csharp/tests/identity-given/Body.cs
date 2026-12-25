using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public interface IHurt
{
    void Hurt(int by, Body from);
}

// What the Watcher and the rows call for another entity: methods that change its fields, its Transform and the object
// they are handed, that start its coroutines, that an Armored overrides, and one with a type parameter
public class Body : SimulatedIdentity, IHurt
{
    public int hp = 20, shoved, burns, asked;
    public Body next;

    public virtual void Take(int by) => hp -= by;

    public virtual IEnumerator Burn()
    {
        burns += 1;
        yield return new WaitForSeconds(0.2f);
        burns += 10;
    }

    public void Shove(float by)
    {
        shoved += 1;
        transform.localPosition += new Vector3(by, 0, 0);
    }

    public int Bleed()
    {
        StartCoroutine(Burn()); // expect: PCS0915
        return hp;
    }

    public T Keep<T>(T kept)
    {
        asked += 1;
        return kept;
    }

    public Body Next()
    {
        asked += 10;
        return next;
    }

    public void Hurt(int by, Body from)
    {
        hp -= by;
        from.asked += 100;
    }
}
