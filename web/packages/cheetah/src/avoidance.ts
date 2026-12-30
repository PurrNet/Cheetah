/** How well a `PurrNavMeshAgent` goes around the others and what's in the way, by the names of Unity's. */
export enum ObstacleAvoidanceType {
    /** It goes around nobody, and is only kept from standing in the others. */
    NoObstacleAvoidance = 0,
    LowQualityObstacleAvoidance = 1,
    MedQualityObstacleAvoidance = 2,
    GoodQualityObstacleAvoidance = 3,
    /** It goes around the most of those near it. */
    HighQualityObstacleAvoidance = 4,
}
