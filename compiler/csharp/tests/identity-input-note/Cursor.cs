using PurrNet.Cheetah.Unity;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Cursor : MonoBehaviour
{
    void Update() => PurrRunner.current.SetInput(new Aim
    {
        at = Camera.main.ScreenToWorldPoint(Input.mousePosition),
        fire = Input.GetMouseButton(0),
        kick = new Vector2(Input.GetAxisRaw("Mouse X"), Input.GetAxisRaw("Mouse Y")), // this frame's
        reload = Input.GetKeyDown(KeyCode.R),
    });
}
