using UnityEngine;

// Saved on Windows: a byte order mark and CRLF line endings, which the port keeps.
public class Counter : MonoBehaviour
{
    public int count;

    void Awake()
    {
        count = 10;
    }

    void FixedUpdate()
    {
        count -= 1;
    }
}
