using UnityEngine;
using UnityEngine.AI;

// One that sets what the match's agent hasn't. Written with a PurrNavMeshAgent it wouldn't compile, so its agent stays
// Unity's, and what's in the way is said at its line.
public class Guard : MonoBehaviour
{
    public Transform post;
    NavMeshAgent agent;

    void Start()
    {
        agent = GetComponent<NavMeshAgent>();
        agent.autoTraverseOffMeshLink = false;
    }

    void Update()
    {
        agent.SetDestination(post.position);
    }
}
