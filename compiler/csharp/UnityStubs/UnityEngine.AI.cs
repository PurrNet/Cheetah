// Unity's navigation, as far as the lowering's tests and the package's PurrNavMeshAgent name it, written by hand from Unity's
// documented names: what the simulation's code is told of it (PCS0510, PCS0108, PCS0300; Lowering/Lowerer.cs,
// NavigationWords), and the NavMeshObstacle and the links it turns (Lowering/Lowerer.Unity.Agents.cs). Nothing here finds a path.

namespace UnityEngine.AI
{
    public enum NavMeshPathStatus { PathComplete = 0, PathPartial = 1, PathInvalid = 2 }

    public enum ObstacleAvoidanceType { NoObstacleAvoidance = 0, LowQualityObstacleAvoidance = 1, MedQualityObstacleAvoidance = 2, GoodQualityObstacleAvoidance = 3, HighQualityObstacleAvoidance = 4 }

    public struct NavMeshBuildSettings
    {
        public int agentTypeID { get; set; }
    }

    public struct NavMeshHit
    {
        public Vector3 position { get; set; }
        public Vector3 normal { get; set; }
        public float distance { get; set; }
        public int mask { get; set; }
        public bool hit { get; set; }
    }

    public sealed class NavMeshPath
    {
        public Vector3[] corners => new Vector3[0];
        public NavMeshPathStatus status => NavMeshPathStatus.PathInvalid;
        public int GetCornersNonAlloc(Vector3[] results) => 0;
        public void ClearCorners() { }
    }

    public static class NavMesh
    {
        public const int AllAreas = -1;
        public static float avoidancePredictionTime { get; set; }
        public static int pathfindingIterationsPerFrame { get; set; }
        public static int GetSettingsCount() => 0;
        public static NavMeshBuildSettings GetSettingsByIndex(int index) => default;
        public static string GetSettingsNameFromID(int agentTypeID) => "";
        public static int GetAreaFromName(string areaName) => -1;
        public static bool SamplePosition(Vector3 sourcePosition, out NavMeshHit hit, float maxDistance, int areaMask) { hit = default; return false; }
        public static bool CalculatePath(Vector3 sourcePosition, Vector3 targetPosition, int areaMask, NavMeshPath path) => false;
        public static bool Raycast(Vector3 sourcePosition, Vector3 targetPosition, out NavMeshHit hit, int areaMask) { hit = default; return false; }
    }

    public class NavMeshAgent : Behaviour
    {
        public Vector3 destination { get; set; }
        public float speed { get; set; }
        public float acceleration { get; set; }
        public float angularSpeed { get; set; }
        public float stoppingDistance { get; set; }
        public float remainingDistance => 0f;
        public bool pathPending => false;
        public bool hasPath => false;
        public bool isStopped { get; set; }
        public bool isOnNavMesh => false;
        public bool updateRotation { get; set; }
        public bool updateUpAxis { get; set; }
        public float baseOffset { get; set; }
        public int avoidancePriority { get; set; }
        public ObstacleAvoidanceType obstacleAvoidanceType { get; set; }
        public bool autoTraverseOffMeshLink { get; set; }
        public bool isOnOffMeshLink => false;
        public OffMeshLinkData currentOffMeshLinkData => default;
        public OffMeshLinkData nextOffMeshLinkData => default;
        public void CompleteOffMeshLink() { }
        public void ActivateCurrentOffMeshLink(bool activated) { }
        public bool autoRepath { get; set; }
        public bool isPathStale => false;
        public NavMeshPathStatus pathStatus => NavMeshPathStatus.PathInvalid;
        public Vector3 velocity { get; set; }
        public NavMeshPath path { get; set; }
        public bool SetDestination(Vector3 target) => false;
        public bool CalculatePath(Vector3 targetPosition, NavMeshPath path) => false;
        public void ResetPath() { }
        public bool Warp(Vector3 newPosition) => false;
    }

    public enum OffMeshLinkType { LinkTypeManual = 0, LinkTypeDropDown = 1, LinkTypeJumpAcross = 2 }

    public struct OffMeshLinkData
    {
        public bool valid => false;
        public bool activated => false;
        public OffMeshLinkType linkType => default;
        public Vector3 startPos => default;
        public Vector3 endPos => default;
        public Object owner => null;
    }

    public sealed class OffMeshLink : Behaviour
    {
        public bool activated { get; set; }
        public bool occupied => false;
        public float costOverride { get; set; }
        public bool biDirectional { get; set; }
        public int area { get; set; }
        public bool autoUpdatePositions { get; set; }
        public Transform startTransform { get; set; }
        public Transform endTransform { get; set; }
        public void UpdatePositions() { }
    }

    public enum NavMeshObstacleShape { Capsule = 0, Box = 1 }

    public sealed class NavMeshObstacle : Behaviour
    {
        public NavMeshObstacleShape shape { get; set; }
        public Vector3 center { get; set; }
        public Vector3 size { get; set; }
        public float radius { get; set; }
        public float height { get; set; }
        public Vector3 velocity { get; set; }
        public bool carving { get; set; }
        public bool carveOnlyStationary { get; set; }
        public float carvingMoveThreshold { get; set; }
        public float carvingTimeToStationary { get; set; }
    }
}

// ...and the component of Unity's AI Navigation package, as its 2.0 has it
namespace Unity.AI.Navigation
{
    public class NavMeshLink : UnityEngine.MonoBehaviour
    {
        public int agentTypeID { get; set; }
        public UnityEngine.Vector3 startPoint { get; set; }
        public UnityEngine.Vector3 endPoint { get; set; }
        public UnityEngine.Transform startTransform { get; set; }
        public UnityEngine.Transform endTransform { get; set; }
        public float width { get; set; }
        public float costModifier { get; set; }
        public bool bidirectional { get; set; }
        public bool autoUpdate { get; set; }
        public int area { get; set; }
        public bool activated { get; set; }
        public bool occupied => false;
        public void UpdateLink() { }
    }
}
