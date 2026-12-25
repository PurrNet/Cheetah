using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// The corpus's WaveSurvival/ObjectPool.cs as `purr port` leaves it, but its `Get<T>(key, position) where T :
// Component`, a generic method, which the simulation doesn't lower yet: a pool of objects made under it and kept off,
// one queue for each kind in a dictionary, and a dictionary from each object to its kind.
public class ObjectPool : SimulatedIdentity
{
    public static ObjectPool Instance;

    [System.Serializable]
    public class Pool
    {
        public string key;
        public GameObject prefab;
        public int prewarm = 20;
    }

    public List<Pool> pools;

    private Dictionary<string, Queue<GameObject>> available = new Dictionary<string, Queue<GameObject>>();
    private Dictionary<GameObject, string> keyOf = new Dictionary<GameObject, string>();
    private Dictionary<string, GameObject> prefabs = new Dictionary<string, GameObject>();

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        Instance = this;

        foreach (Pool pool in pools)
        {
            prefabs[pool.key] = pool.prefab;
            Queue<GameObject> queue = new Queue<GameObject>();
            for (int i = 0; i < pool.prewarm; i++)
            {
                GameObject obj = CreateNew(pool.key);
                obj.SetActive(false);
                queue.Enqueue(obj);
            }
            available[pool.key] = queue;
        }
    }

    GameObject CreateNew(string key)
    {
        GameObject obj = Instantiate(prefabs[key], transform); // expect: PCS0918
        keyOf[obj] = key;
        return obj;
    }

    public GameObject Get(string key, Vector3 position, Quaternion rotation)
    {
        if (!available.ContainsKey(key))
        {
            Debug.LogWarning("Pool with key " + key + " doesn't exist.");
            return null;
        }

        GameObject obj = available[key].Count > 0 ? available[key].Dequeue() : CreateNew(key); // expect: PCS0918
        obj.transform.SetPositionAndRotation(position, rotation); // expect: PCS0903 PCS0938
        obj.SetActive(true);
        return obj;
    }

    public void Return(GameObject obj)
    {
        if (!obj.activeSelf) return;

        obj.SetActive(false); // expect: PCS0938
        if (keyOf.TryGetValue(obj, out string key))
        {
            available[key].Enqueue(obj);
        }
        else
        {
            Destroy(obj);
        }
    }
}
