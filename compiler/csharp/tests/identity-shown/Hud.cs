// Plain C#: a script of the game's that is no part of the simulation, and a static method that reaches Unity.
// A simulated class calls either in a View (its line of its own is refused, PCS0548).
using PurrNet.Cheetah;
using UnityEngine;

public class Hud : MonoBehaviour
{
    public void Show(int score, int before) => PlayerPrefs.SetInt("score", score - before);
    public void Credit(Entity by, bool last) => PlayerPrefs.SetString("credit", (by == default ? "nobody" : "somebody") + (last ? ", at last" : ""));
}

public static class Effects
{
    public static void Flash(Color color, float seconds) => PlayerPrefs.SetFloat("flash", seconds);
}
