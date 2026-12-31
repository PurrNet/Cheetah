public class Ball : MonoBehaviour
{
    [Match] int x;

    [Dev] void Cheat() { x = 100; }

    void SimulateTick()
    {
        var step = Time.unscaledDeltaTime;
        Cheat();
    }

    void Update()
    {
        Instantiate(this);
        Hit.Raise(1);
        SceneManager.LoadScene("Pit");
        gameObject.AddComponent<Ball>();
        Destroy(gameObject);
    }

    void Awake()
    {
        Spawn(new Ball(), new Ball());
        Span<int> all = stackalloc int[100000];
    }
}

public class Gun : MonoBehaviour
{
    public Disc puck;

    void Shoot()
    {
        var made = Instantiate(puck, Vector3.zero, Quaternion.identity);
    }
}
