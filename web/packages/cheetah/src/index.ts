// @purrnet/cheetah: a PurrNet Cheetah game on a web page. It draws nothing:
// @purrnet/three shows the game with Three.js. Simulated classes are written with what's here
// and lowered to the game by @purrnet/vite.

export { Session, Simulation } from "./simulation.js";
export type { ComponentRows } from "./rows.js";
export type { ComponentOf, ConsoleKey, Disconnected, DisconnectReason, FieldOf, HostingMode, HotReloadDetail, LateJoiners, ListenOptions, LoadOptions, SessionResult, Status, TimeTravelOptions, TravelInfo } from "./simulation.js";
export { AuthenticationResult, MatchAuthenticator } from "./authentication.js";
export { MatchPacket } from "./packets.js";
export type { PacketClass } from "./packets.js";
export { PurrError } from "./errors.js";
export type { PurrErrorCode } from "./errors.js";
export type { Command, Component, Entity, Game, GameEvent, GameFile, Rotation, Singleton, Vector2, Vector3, Vector4 } from "./types.js";
export { Quat, Vec2, Vec3 } from "./math.js";
export type { f32, i32 } from "./math.js";
export {
    absolute, accumulate, after, before, command, defineEntity, dontExtrapolate, Events, Input, local, Match, MatchEvent, matchResult, noPlayer, on, onChanged, position, precision, rotation, SharedComponent, shouldPredict, simulate, Simulated, Stages,
    dev, verified, view, View, viewCall, withOwnership, secret, native, worker, Workers, PlayerCamera,
} from "./authoring.js";
export type {
    Button,
    Camera,
    DefinedEntity,
    Devices,
    EntityDefinition,
    EntityHandle,
    EntityInstance,
    EntitySlot,
    EntitySpawnValues,
    EntityTarget,
    EventValues,
    FieldsOf,
    Gamepad,
    Keyboard,
    Mouse,
    OrderTarget,
    PhysicsComponent,
    PlayerID,
    Pointer,
    Ray,
    ResolvedSlot,
    Screen,
    TrackedTransform,
    Sender,
    SimulatedClass,
    SlotOverride,
    SpawnValues,
    Stage,
    ViewOptions,
    WorkerPriority,
    WorkerStartOptions,
    WorkerTask,
} from "./authoring.js";
export { Physics3D } from "./physics3d.js";
export type { BodyType } from "./physics3d.js";
export { Physics2D } from "./physics2d.js";
export { Geometry, PurrMeshCollider } from "./geometry.js";
export { Navigation, PathStatus } from "./navigation.js";
export { ObstacleAvoidanceType } from "./avoidance.js";
export { PurrNavMeshAgent } from "./nav-agent.js";
export type { PurrNavMeshAgentOptions } from "./nav-agent.js";
export { NavMeshObstacleShape, PurrNavMeshObstacle } from "./nav-obstacle.js";
export type { PurrNavMeshObstacleOptions } from "./nav-obstacle.js";
export { PurrNavMeshLink } from "./nav-link.js";
export type { OffMeshLinkData, PurrNavMeshLinkOptions } from "./nav-link.js";
export { Chunk, Chunks, Int3 } from "./chunks.js";
export { Audience, Visibility, VisibilityGroup } from "./visibility.js";
export { BehaviorStatus, BehaviorTree } from "./behavior-trees.js";
export type { BehaviorNode } from "./behavior-trees.js";
export { AnimatorController, PurrAnimator } from "./animator.js";
export type {
    AnimatorBlend1DChildDef,
    AnimatorBlend1DDef,
    AnimatorClipEventDef,
    AnimatorConditionDef,
    AnimatorConditionOp,
    AnimatorControllerDef,
    AnimatorLayerDef,
    AnimatorParamDef,
    AnimatorParamKind,
    AnimatorStateDef,
    AnimatorStateInfo,
    AnimatorTransitionDef,
    AnimatorTransitionInfo,
    PurrAnimatorOptions,
} from "./animator.js";
