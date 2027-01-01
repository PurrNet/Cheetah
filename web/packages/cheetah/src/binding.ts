// @purrnet/cheetah/binding: what a binding (@purrnet/three, and those for other renderers) reads the game through.
// A game's page doesn't need it. A renderer's binding extends ModelSimulation.

export { ModelSimulation, type ModelParts, type ModelPartsHost, type Shows } from "./models.js";
export type { InstanceBounds, ModelInstances } from "./instances.js";
export { FramePacket, PacketEntity } from "./packet.js";
export { SectionKind } from "./embed.g.js";
export type { PacketHeader, Section } from "./packet.js";
export type { FrameListener, PurrPage, Schema, SimulationKind } from "./simulation.js";
export type { SchemaEnum, SchemaField, SchemaShape, SchemaType } from "./values.js";
export { described, inMeters, PurrError } from "./errors.js";
export { authenticatorOf, nameAuthenticator, validated } from "./authentication.js";
export type { AuthenticationResult, MatchAuthenticator } from "./authentication.js";
export { workerHost } from "./simulation.js";
export { bindWorkers, bindEntity, bindEvent, bindInput, bindSimulated, boundEntities, entityInfo, simulatedInfo } from "./authoring.js";
export type { AskedComponent, DefinedEntityInfo, DefinedEntitySlotInfo, EventInfo, HeardInfo, InputInfo, SimulatedInfo } from "./authoring.js";
export { bindPlain, bindStructs } from "./values.js";
export { bindShared } from "./shared.js";
export type { SharedCommand, SharedInfo } from "./shared.js";
export { bindPacket } from "./packets.js";
export { lockConstant } from "./constants.js";
export { bindLocal, trackLocal } from "./local-commands.js";

export { bindNative } from "./native.js";
