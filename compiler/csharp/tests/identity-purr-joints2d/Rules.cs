// The package's 2D joints in simulated code, run (compiler/tests/e2e/identity_purr_joints2d_run_test.c, which ticks
// the Purr this folder lowers to with the Box2D package). rigs.tprefab is what the bake writes of each rig: an object
// with its PurrRigidbody2D and the joint under it, its own body Box2D's `a`, the connected one or the joint's own
// static body `b`; compiler/tests/e2e/identity_purr_joints2d_scene.purr makes them. Each class finds its joint with
// `GetComponent`, reads it and changes it.
//
// - a wheel at x 0 on a hinge to the world, whose motor its code turns on;
// - a gate at x 5 hinged at its left edge, whose limits its code sets: it falls to its upper limit;
// - a lift at x 10 on a slider up, driven down by its motor;
// - a pendulum at x 17 on a rope of 2 meters, made 1;
// - a box at x 20 on a spring, made stiffer;
// - a box at x 25 welded to a hook, its Break Force lowered under its weight, and one at x 27 that holds;
// - a ball at x 30 on a rope, its joint turned off and then destroyed;
// - a box at x 35 held by a friction joint, a wheel at x 40 on a wheel joint: their members read and set.

using PurrNet.Cheetah;

[assembly: Settings(title = "The package's 2D joints from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }
