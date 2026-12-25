using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// An object whose coroutines take more than its own fields: its Transform too, to move it or only to read where it is.
// Each is started on it by another object, and gets every component of this object again each time it goes on.
public class Fighter : SimulatedIdentity
{
    public int hp = 100;
    public int falls;
    public float seenAt;

    public void Hurt(int by)
    {
        hp -= by;
        if (hp <= 0) StartCoroutine(Respawn()); // expect: PCS0915
    }

    // Changes a field and the place, before its wait (inside the call that starts it) and after
    public IEnumerator Respawn()
    {
        falls += 1;
        transform.position += Vector3.down;
        yield return new WaitForSeconds(0.2f);
        hp = 100;
        transform.position = new Vector3(0, 5, 0);
    }

    // Only reads the place
    public void Look() => StartCoroutine(Looking()); // expect: PCS0915

    public IEnumerator Looking()
    {
        yield return new WaitForSeconds(0.1f);
        seenAt = transform.position.y;
    }
}
