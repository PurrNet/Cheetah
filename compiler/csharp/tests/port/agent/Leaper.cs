using UnityEngine;
using UnityEngine.AI;

// One that brings itself over its links, as Unity's own example does, and a class beside it that is handed what it says of one.
[RequireComponent(typeof(NavMeshAgent))]
public class Leaper : MonoBehaviour
{
    public LinkNotes notes;
    NavMeshAgent agent;
    float t;
    Vector3 from;

    void Start()
    {
        agent = GetComponent<NavMeshAgent>();
        agent.autoTraverseOffMeshLink = false;
    }

    void Update()
    {
        if (!agent.isOnOffMeshLink) { t = 0; from = transform.position; return; }
        OffMeshLinkData data = agent.currentOffMeshLinkData;
        notes.Took(data);
        t = Mathf.Min(1, t + Time.deltaTime / 0.5f);
        transform.position = Vector3.Lerp(from, data.endPos + Vector3.up * agent.baseOffset, t) + Vector3.up * (8f * (t - t * t));
        if (t >= 1) agent.CompleteOffMeshLink();
    }
}
