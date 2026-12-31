using UnityEngine;
using UnityEngine.UI;

public class Hud : MonoBehaviour
{
    public Shop shop;
    public Text clock;

    void Update() => clock.text = $"{shop.open} {shop.quiet} {shop.price}";
}
