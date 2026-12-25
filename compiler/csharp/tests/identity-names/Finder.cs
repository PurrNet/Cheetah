using PurrNet.Cheetah;
using UnityEngine;

// Finds what is under its object by name, and objects of the scene, each tick; the second tick moves Spare after the
// others, and the third turns the Beacon off, which `GameObject.Find` then finds no more and `transform.Find` still does.
// Each tick it numbers its children through GetChild too.
public class Finder : SimulatedIdentity
{
    const string MuzzleName = "Muzzle";
    public int ticks, numbered, muzzleX, gunX, missing, padX, topX, dropX, beaconOn, beaconFound, spareAt, order, turns, firstTwo, past;

    [Simulate]
    void Tick()
    {
        ticks++;
        Transform muzzle = transform.Find(MuzzleName);
        muzzleX = muzzle != null ? (int)muzzle.localPosition.x : -1;
        Transform gun = transform.Find("Body/Gun");
        gunX = gun != null ? (int)gun.position.x : -1;
        missing = transform.Find("Gun") == null ? 1 : 0;
        GameObject pad = GameObject.Find("Base/Pad");
        padX = pad != null ? (int)pad.transform.position.x : -1;
        GameObject top = GameObject.Find("/Base");
        topX = top != null ? (int)top.transform.position.x : -1;
        GameObject drop = GameObject.Find("DropOff");
        dropX = drop != null ? (int)drop.transform.position.x : -1;
        beaconOn = GameObject.Find("Beacon") != null ? 1 : 0;
        beaconFound = transform.Find("Beacon") != null ? 1 : 0;
        spareAt = transform.Find("Spare").GetSiblingIndex(); // expect: PCS0938
        order = 0;
        for (int i = 0; i < transform.childCount; i++)
            order = order * 10 + (int)transform.GetChild(i).localPosition.x;
        if (ticks == 2)
            transform.Find("Spare").SetAsLastSibling();
        if (ticks == 3)
            transform.Find("Beacon").gameObject.SetActive(false); // expect: PCS0938
    }

    // A change through each child GetChild gives, in a counted loop: an Edit of the child's Mark inside the loop
    [Simulate]
    void Number()
    {
        numbered++;
        for (int i = 0; i < transform.childCount; i++)
            transform.GetChild(i).GetComponent<Mark>().n = numbered * 10 + i; // expect: PCS0938
    }

    // The number read beside the child, over a turn passed over and one that ends the loop; a loop below another number,
    // and one past the last child, where GetChild gives none
    [Simulate]
    void Turns()
    {
        turns = 0;
        for (int i = 0; i < transform.childCount; i++)
        {
            int x = (int)transform.GetChild(i).localPosition.x;
            if (x == 3) continue;
            if (i == 3) break;
            turns = turns * 100 + i * 10 + x;
        }
        firstTwo = 0;
        for (int i = 0; i < 2; i++)
            firstTwo = firstTwo * 10 + (int)transform.GetChild(i).localPosition.x;
        past = 0;
        for (int i = 0; i < transform.childCount + 2; i++)
        {
            Transform child = transform.GetChild(i);
            if (child == null) past += i;
        }
    }
}
