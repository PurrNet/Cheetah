using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;

// A plain MonoBehaviour with both usings: every name UnityEngine and the API share is Unity's, and the API's other
// names (Entity, BlendShape) are still the API's by `using PurrNet.Cheetah;`. Nothing of it is lowered. With
// UnityEngine.SceneManagement too, `Scene` is Unity's (Purr's is PurrNet.Cheetah.Builtins.Scene).
public class Hud : MonoBehaviour
{
    public Scene shownIn;
    public Transform follow;
    public Animation clip;
    [Min(1)] public int lines = 3;
    public Entity shown;
    public BlendShape smile;
    Pose last;

    void Update()
    {
        if (!Application.isPlaying || follow == null) return;
        if (!shownIn.IsValid()) shownIn = SceneManager.GetActiveScene();
        last = new Pose(follow.position, follow.rotation);
        transform.position = Vector3.Lerp(transform.position, last.position, Time.deltaTime);
        if (clip != null && !clip.isPlaying) clip.Play();
    }

    public void Touched(Touch touch)
    {
        var step = Snapping.Snap(Random.Range(0f, 1f), 0.25f);
        if (touch.phase == TouchPhase.Began) Debug.Log($"touched at {touch.position}, {step}");
    }
}
