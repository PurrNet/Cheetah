using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Is hurt, can't be for a moment after, falls and comes back
public class Health : SimulatedIdentity
{
    public int hp = 5, hits, deaths;
    public float safe;
    public bool safeNow;

    public void Hurt(int by)
    {
        if (safeNow) return;
        hits++;
        hp = Mathf.Max(0, hp - by);
        if (safe > 0) StartCoroutine(Safe());
        if (hp == 0) Die();
    }

    void Die()
    {
        deaths++;
        gameObject.SetActive(false);
    }

    IEnumerator Safe()
    {
        safeNow = true;
        yield return new WaitForSeconds(safe);
        safeNow = false;
    }
}
