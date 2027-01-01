## A player's camera as their input says, every tick: where it is, how it's turned and its lens. Every input carries
## the camera of the player's viewport, so simulated code reads any player's, to cull or aim by what that player sees.
## Read it in any simulated code with [method PlayerCamera.of], but not in a function that waits or a worker.
class_name PlayerCamera
extends RefCounted

## Where the camera is, to a tenth of a millimetre.
var position := Vector3.ZERO

## How it's turned, to 1/16777216 of a turn about each axis.
var rotation := Quaternion.IDENTITY

## The vertical field of view in degrees, to a hundredth (a camera keeping its width has it converted).
var fov := 0.0

## The viewport's width over its height, to 1/10000.
var aspect := 0.0

## The near clip plane's distance, to the millimetre.
var near := 0.0

## The far clip plane's distance, to the millimetre.
var far := 0.0

## Whether the camera is orthogonal.
var orthographic := false

## The orthogonal view's height, to the millimetre (a camera keeping its width has it converted).
var size := 0.0


## The player's camera as their input in this tick says: zeros before their first input, and where their viewport has
## no current Camera3D. In a 2D match it's what their viewport shows of the canvas: [member position] is its middle and
## [member size] its height, in pixels. A player who isn't in the match gives the host's.
static func of(_player: int) -> PlayerCamera:
	return new()
