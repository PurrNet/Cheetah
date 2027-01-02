using UnityEngine;

// What Reset and OnValidate call sets what the object starts with, as they do themselves: no command is made of it
public class Kart : MonoBehaviour
{
    public float speed = 5f;
    public float top;
    public int lives;
    int kept;

    void Reset()
    {
        speed = 8f;
        Initialize();
    }

    void OnValidate()
    {
        top = speed * 2f;
        Initialize();
        Recount();
    }

    void Initialize()
    {
        if (lives < 1) lives = 1;
    }

    void Recount() => kept = lives * 2;

    void Update()
    {
        if (Input.GetKeyDown(KeyCode.R)) Initialize();
        transform.localPosition += Vector3.forward * Mathf.Min(top, speed) * Time.deltaTime;
    }
}
