# Chunks

An endless world in chunks, in namespace `Chunks`: each player is sent only the chunks near their `Viewer`, chunks are
made as players come near (`Loading`: the game fills them) and let go when nobody has been near for a while
(`Unloading`: the game saves them), with dimensions kept apart. Ordinary Purr over the match's `Visibility` groups.

```sh
purr add chunks
```

The [developer pages](https://purrnet.dev/docs/cheetah/world/endless-worlds) say what it does in each engine.
