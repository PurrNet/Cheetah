using UnityEngine;

// Keeps the camera behind its target, eased: put there as it starts, then each frame after the other scripts.
public class CameraFollow : MonoBehaviour
{
    public Transform target;
    public Vector3 offset = new Vector3(0, 5, -10);
    public float smoothTime = 0.2f;
    Vector3 velocity;

    void Start()
    {
        transform.position = target.position + offset;
    }

    void LateUpdate()
    {
        transform.position = Vector3.SmoothDamp(transform.position, target.position + offset, ref velocity, smoothTime);
    }
}
