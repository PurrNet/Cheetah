<!-- Written by the framework's docs tool from its shared page link-project.md: edit that page and write it again, not this file. -->

# Link your PurrNet project

A PurrNet project is your game on [purrnet.dev](https://purrnet.dev). It's free. Its rooms, players and matches show on
its dashboard.

**While you play from the editor, you don't need one.** A built game does: without a project it can't open or join
[Consensus rooms](consensus.md), except in a web build published to a [temporary link](share-link.md).

## Link it

1. Open **Edit > Project Settings > PurrNet Cheetah**. The PurrRunner's Inspector has the same buttons.
2. Pick one:
   - **You have a project on purrnet.dev**: press **Use Existing...**, then choose it in **Your projects**.
   - **You don't have one yet**: press **Sign In & Link Free Project** (**Link Free Project** once you're signed in). It
     makes a project named after your game.

   If you aren't signed in, your browser opens for that first.
3. **Project** now shows its name. Build your game again: one you built before has no project.

The link is saved in your project's settings, so everyone who works on the game gets it. Each of them signs in once, as a
member of the project.

**Unlink** forgets the project here. It stays on purrnet.dev.

### From a script or a command line

`PurrProjectLink`, in `PurrNet.Cheetah.Editor`, does the same from an editor script:

```csharp
PurrProjectLink.Use("pk_pub_...");                  // Links a project you have
string key = await PurrProjectLink.CreateAsync();   // Makes a free one and links it
```

`CreateAsync` needs an editor that is signed in, and returns the project already linked if there is one. If it can't, its
exception says why. With the editor closed, one command does either (leave out `-quit`: it ends by itself):

`Unity -batchmode -projectPath <project> -executeMethod PurrNet.Cheetah.Editor.PurrProjectLink.Batch -purrProject pk_pub_...`

Without `-purrProject` it makes a free project.

**With a NetworkManager and PurrTransport**, link it in the transport's Inspector instead: **Install PurrServices & link**,
or **Tools > PurrNet > PurrServices** once that's installed.

## On a build machine

Nobody is signed in there. Set `PURR_CONSENSUS_PUBLISHER_TOKEN` to the token on your project's **Relay** page, and keep
it out of the game and the repository.
