using UnityEngine;

// Selects a unit with the mouse and orders it to attack: a script of the camera's, which the port leaves alone, and
// which calls the unit's methods the simulation calls too.
public class Selection : MonoBehaviour
{
    public Camera view;
    public Unit chosen;
    public Unit enemy;

    void Update()
    {
        if (Input.GetMouseButtonDown(0))
            chosen.RequestSetSelected(true);
        if (Input.GetMouseButtonDown(1))
            chosen.RequestAttack(enemy);
    }
}
