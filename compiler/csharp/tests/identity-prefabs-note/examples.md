# Prefabs and `Instantiate`

```csharp
public class Enemy : SimulatedIdentity
{
    public int health = 10;
    public Spawner from;
}

public class Bullet : SimulatedIdentity
{
    public float speed = 5;
    public Spawner owner;
}

public class Spawner : SimulatedIdentity
{
    public Enemy enemyPrefab;         // A prefab asset, set in the Inspector: Prefab<Enemy>
    public GameObject bulletPrefab;   // Prefab<Bullet>: every object made from it is asked for its Bullet
    public Transform muzzle;          // An object of the scene: an entity
    public Enemy last;                // The enemy made last: an entity
    public float every = 1, wait;

    // system (Transform transform, mut Spawner spawner, Time time): across threads
    [Simulate]
    void Wave()
    {
        wait -= Match.deltaTime;
        if (wait > 0 || enemyPrefab == null) return;
        wait = every;
        var enemy = Instantiate(enemyPrefab, transform.position, Quaternion.identity);
        enemy.health = 50;
        enemy.from = this;
        last = enemy;
    }

    // system (Spawner spawner, World world): across threads
    [Simulate]
    void Shoot()
    {
        if (last == null) return;
        var shot = Instantiate(bulletPrefab, muzzle.position, muzzle.rotation); // expect: PCS0938
        shot.GetComponent<Bullet>().owner = this;
    }
}
```
