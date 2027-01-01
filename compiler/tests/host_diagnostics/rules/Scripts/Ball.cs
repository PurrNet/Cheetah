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

public struct Row
{
    int stored;
    public int Worth { set => stored = value; }
    public Row[] From { set => stored = 100 + value[0].stored; }
    public Shelf Whole { set => stored = 100 + value.rows[0].stored; }
}

public struct Shelf : IEvent
{
    public Row[] rows;
}

public class Rack : MonoBehaviour
{
    void SimulateTick()
    {
        var rows = new[] { new Row() };
        rows[0].Worth = 3;
        rows[0].From = rows;
        rows[0].Whole = new Shelf { rows = rows };
        GetComponent<Ball>().x = rows[0].stored;
    }
}
