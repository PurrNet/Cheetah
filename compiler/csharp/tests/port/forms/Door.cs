using UnityEngine;

// Opened once it is spawned, and it has a method of the name the handler would take
public class Door : MonoBehaviour
{
    public bool open;

    void Start()
    {
        open = true;
    }

    public bool OnSpawned() => open;
}
