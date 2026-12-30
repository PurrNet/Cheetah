using UnityEngine;
using UnityEngine.AI;

// A door whose NavMeshObstacle carves: the match reads and sets the same component, so its lines stay as they are.
public class Door : MonoBehaviour
{
    public float opensAt = 5;
    [SerializeField] NavMeshObstacle blocks;
    bool open;

    void Start()
    {
        blocks.carving = true;
        blocks.carveOnlyStationary = false;
        blocks.size = new Vector3(2, 2, 0.2f);
    }

    void Update()
    {
        if (open || Time.time < opensAt)
            return;
        open = true;
        blocks.enabled = !open;
    }
}
