/** How well a `PurrNavMeshAgent` goes around the others and what's in the way, by the names of Unity's. */
export enum ObstacleAvoidanceType {
    /** It goes around nobody, and is only kept from standing in the others. */
    NoObstacleAvoidance = 0,
    /** It goes around few of those near it. */
    LowQualityObstacleAvoidance = 1,
    /** It goes around more of those near it. */
    MedQualityObstacleAvoidance = 2,
    /** It goes around most of those near it. */
    GoodQualityObstacleAvoidance = 3,
    /** It goes around the most of those near it. */
    HighQualityObstacleAvoidance = 4,
}
