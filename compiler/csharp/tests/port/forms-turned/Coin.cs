using UnityEngine;

// Worth five once it starts, and switched off once it is old: Unity starts it when it is first on
public class Coin : MonoBehaviour
{
    public int value;
    public float age;

    void Start()
    {
        value = 5;
    }

    void Update()
    {
        age += Time.deltaTime;
        if (age > 3)
            gameObject.SetActive(false);
    }
}
