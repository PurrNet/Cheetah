# Behavior trees

Behavior trees for the match's AI, in namespace `BehaviorTrees`: sequences, selectors, inverters, succeeders,
repeats, cooldowns and waits. An entity's place in a tree is a `Mind`, a field of its component, and a `tree` statement in
the game's own code runs it, each leaf a call with the game's own state. Deterministic and rolled back as any component.

```sh
purr add behaviortrees
```

The [developer pages](https://purrnet.github.io/Cheetah/behavior-trees.html) say what it does in each engine.
