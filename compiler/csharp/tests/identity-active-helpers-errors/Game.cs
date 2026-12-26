// A simulated object turned on or off through a method that isn't the simulation's: in a view, which would turn it on
// this machine and leave the match's as it was (PCS0553), and in simulated code, where the method is plain C# and no
// View would mend it (PCS0510). One that turns what only shows is a view's, as before (PCS0548 says so in simulated code).

using PurrNet.Cheetah;
using UnityEngine;

public struct Hit : IEvent { }

// No simulated class: nothing of it is the simulation's
public class Dimmer : MonoBehaviour
{
    public void Dim(GameObject obj) => obj.SetActive(false);
}

public static class Turns
{
    public static void Turn(GameObject obj, bool on) => obj.SetActive(on);
    public static void Through(GameObject obj) => Turn(obj, false);
    public static void Ask(this GameObject obj) => obj?.SetActive(false);
    public static void Show(GameObject shown, bool on) => shown.SetActive(on);

    // Of any component, which the simulation has no type for
    public static void Any(Component any, bool on) => any.gameObject.SetActive(on);
    public static void Each<T>(T each) where T : Component => each.gameObject.SetActive(false);
    public static void Disable(MonoBehaviour script) => script.enabled = false;

    // Handed a simulated object by one call and Unity's own by another
    public static void Either(GameObject either) => either.SetActive(false);

    // Asks something else that only Unity has
    public static void Fade(GameObject faded)
    {
        faded.SetActive(false);
        faded.GetComponent<Renderer>().material.color = Color.black;
    }
}
