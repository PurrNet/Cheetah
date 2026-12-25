using PurrNet.Cheetah;
using UnityEngine;

// Turns the others: twice off and twice on (the second of each changes nothing), off and on in one tick, by a value,
// one destroyed while it is off; and of the two saved off (e2e/identity_active_messages_baked.purr, as the bake makes
// them), one destroyed never woken and one woken.
public class Switcher : SimulatedIdentity
{
    public Lit a, b, c;
    public int age;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 3 || age == 4) a.gameObject.SetActive(false); // expect: PCS0938
        if (age == 6 || age == 7) a.gameObject.SetActive(true);
        if (age == 8)
        {
            a.gameObject.SetActive(false);
            a.gameObject.SetActive(true);
        }
        b.gameObject.SetActive(age < 12 || age > 14); // expect: PCS0938
        if (age == 9) c.gameObject.SetActive(false); // expect: PCS0938
        if (age == 10) Destroy(c.gameObject);
        if (age != 2 && age != 5) return;
        foreach (var saved in FindObjectsByType<Lit>(FindObjectsInactive.Include, FindObjectsSortMode.None)) // expect: PCS0933
        {
            if (age == 2 && saved.mark == 5) Destroy(saved.gameObject);
            if (age == 5 && saved.mark == 4) saved.gameObject.SetActive(true);
        }
    }
}
