<!-- Written by the framework's docs tool from its shared page scene-loads.md: edit that page and write it again, not this file. -->

# Restarting, the next level, and scenes beside each other

> **Not in Web (Three.js) yet.** A game made in code loads its scenes with the match's own Scene.Load, Scene.Switch and Scene.Unload.

Simulated code changes the match's scenes with the engine's own call: the level again, the next level, a scene loaded
beside the others and unloaded. A load is the match's: it happens on every machine at the same tick, at the end of
the tick that asked for it, so every player sees the same scenes. It is rolled back and replayed with the match like
anything else simulated code does.

## A scene loaded alone

Loading a scene by itself unloads every scene the match had loaded, and loads that one, a fresh copy, even where it is
the scene that was loaded:

- **Its objects are made again**, as the scene file has them, and hear `EarlySpawned` and `Spawned` as at the start.
- **What the old scene had goes with it**, including the objects spawned in it, such as the players' bodies. Their
  `Destroyed` handlers run.
- **The old scene's plain objects are gone before the new ones wake**, as when the engine loads a scene. A HUD or a
  music player that allows only one of itself finds none from the old scene.
- **Every player joins again.** The new scene's objects hear `PlayerJoined` once for each player in the match, in
  player order, at the start of the next tick, with `e.rejoined` false, since nobody left. So the spawner that gave
  each player a body when they joined gives them one in the new scene, and nothing else needs writing. An object that isn't in the new scene, such as one kept
  across loads, isn't told again.
- **The match goes on.** Its players, their connections, its time, its random numbers and the statics of your classes
  stay as they were. A static that should start over is set back by the code that starts the level.
- **The old scene's waits end**: a coroutine or an awaited function its objects started ends with them, as when the
  engine frees an object.

## Keeping an object across loads

## Scenes beside each other

## Waiting for a load

## Naming a scene

## Reading which scenes are loaded

## What isn't written in simulated code
