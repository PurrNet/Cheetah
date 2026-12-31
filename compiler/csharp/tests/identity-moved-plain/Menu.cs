// A script with no simulated class: Unity's own object, whatever it is on, and simulated ones by their class

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Menu : MonoBehaviour
{
    public Crate crate;
    public List<Crate> crates;
    public Transform panel;
    public GameObject arrow, smoke;
    public Crate cratePrefab;
    Crate ghost;
    readonly List<Crate> ghosts = new List<Crate>();

    void Update()
    {
        crate.transform.position = Vector3.zero; // expect: PCS0948
        crate?.transform.Translate(0, 1, 0); // expect: PCS0948
        foreach (var each in crates) each.transform.Rotate(0, 1, 0); // expect: PCS0948
        crate.lid.localPosition = Vector3.zero; // expect: PCS0506
        crate.lid.Rotate(0, 1, 0); // expect: PCS0948
        crates[0].transform.position = Vector3.zero; // expect: PCS0948

        // Made and left: a player pressing a key and seeing a crate, which is in no match
        if (Input.GetKeyDown(KeyCode.Space)) Instantiate(cratePrefab); // expect: PCS0948
        Instantiate(cratePrefab, Vector3.up, Quaternion.identity); // expect: PCS0948
        if (Input.GetKeyDown(KeyCode.Return)) Instantiate(cratePrefab.gameObject, Vector3.up, Quaternion.identity); // expect: PCS0948
        var thrown = Instantiate(cratePrefab, Vector3.up, Quaternion.identity); // expect: PCS0948
        var dropped = Instantiate(cratePrefab);
        dropped.start = Vector3.up; // expect: PCS0506

        // Unity's own objects
        transform.position = Vector3.zero;
        panel.position = crate.transform.position;
        arrow.transform.Rotate(0, 1, 0);
        Instantiate(smoke, crate.transform.position, Quaternion.identity);
        var place = panel;
        if (crates.Count > 0) place = crate.transform;
        place.position = Vector3.zero;
    }

    // A copy this script keeps, to show where a crate would go, is its own to move
    void Start()
    {
        ghost = Instantiate(cratePrefab);
        ghost.transform.position = Vector3.up;
        var made = Instantiate(cratePrefab);
        made.transform.position = Vector3.up;
        ghosts.Add(made);
        foreach (var each in ghosts) each.transform.Rotate(0, 1, 0);
        ghosts.Add(Instantiate(cratePrefab));
        Instantiate(cratePrefab, panel); // on a menu's stand
        Place(ghost);
    }

    Crate Made() => Instantiate(cratePrefab);
    void Place(Crate placed) => placed.transform.position = Vector3.zero;
}
