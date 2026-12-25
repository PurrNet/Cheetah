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
    });
}
