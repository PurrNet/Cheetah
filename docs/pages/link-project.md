---
title: Link your PurrNet project
features: [networking-purrlay]
---

A PurrNet project is your game on [purrnet.dev](https://purrnet.dev). It's free. Its rooms, players and matches show on
its dashboard.

:::unity godot
**While you play from the editor, you don't need one.** A built game does: without a project it can't open or join
[Consensus rooms](consensus.md), except in a web build published to a [temporary link](share-link.md).
:::

:::godot-csharp
**While you play from the editor, you don't need one.** An exported game does: without a project it can't open or join
[Consensus rooms](consensus.md).
:::

:::web
**On the pages of `npm run dev`, you don't need one.** A released page does: without a project it can't open or join
[Consensus rooms](consensus.md), except while it's published to a [temporary link](share-link.md).
:::

:::unreal
**While you play from the editor, you don't need one.** A packaged game does: without a project it can't open or join
rooms that no player hosts.
:::

:::godot godot-csharp
## Link it

1. Open the **Cheetah** panel, at the bottom of the editor. The link is its first line.
2. Pick one:
   - **You have a project on purrnet.dev**: press **Use Existing...**, then choose it in **Your projects...**.
   - **You don't have one yet**: press **Sign In & Link Free Project** (**Link Free Project** once you're signed in). It
     makes a project named after your game.

   If you aren't signed in, your browser opens for that first.
3. The line now says **Project:** and its name. Export your game again: one you exported before has no project.

You don't copy a key or change anything on purrnet.dev. The link is saved in `project.godot`, so everyone who
works on the game gets it. Each of them signs in once, as a member of the project.

**Unlink** forgets the project here. It stays on purrnet.dev.

### The panel has no link

The link is part of a second addon, `addons/purrnet`. The [addon's zip](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip)
has both. If your project has only `addons/purr`, copy `addons/purrnet` from the zip into your project's `addons` folder and choose
**Project > Reload Current Project**. You don't need to tick **PurrNet** under **Plugins** for the link. Ticked, it adds
**Project > Tools > PurrNet > PurrNet Packages**, which installs and updates our addons.
:::

:::unity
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

```csharp unity fragment
PurrProjectLink.Use("pk_pub_...");                  // Links a project you have
string key = await PurrProjectLink.CreateAsync();   // Makes a free one and links it
```

`CreateAsync` needs an editor that is signed in, and returns the project already linked if there is one. If it can't, its
exception says why. With the editor closed, one command does either (leave out `-quit`: it ends by itself):

`Unity -batchmode -projectPath <project> -executeMethod PurrNet.Cheetah.Editor.PurrProjectLink.Batch -purrProject pk_pub_...`

Without `-purrProject` it makes a free project.

**With a NetworkManager and PurrTransport**, link it in the transport's Inspector instead: **Install PurrServices & link**,
or **Tools > PurrNet > PurrServices** once that's installed.
:::

:::web
## Link it

1. On [purrnet.dev](https://purrnet.dev), open your project, or make a free one. Copy its **public key** from its **API
   keys** page. It starts with `pk_pub_`.
2. Give it to `Simulation.load`:

   ```ts web fragment
   const sim = await Simulation.load(game, { projectKey: "pk_pub_..." });
   ```
3. Run `npm run dev` and open a room. The first time, it's refused with a link that signs you in to purrnet.dev. Sign in
   as a member of the project, and open the room again.
4. Run `npm run build` again: a page you built before has no project.

The public key is safe in your page. Never put a secret key (`sk_`) there.
:::

:::unreal
## Link it

1. On [purrnet.dev](https://purrnet.dev), open your project, or make a free one. Copy its **public key** from its **API
   keys** page. It starts with `pk_pub_`.
2. Paste it in **Project Settings > Plugins > PurrNet Cheetah > Project Key**.
3. Extract [the PurrNet plugin's zip](https://github.com/PurrNet/Cheetah/releases/latest/download/purrnet-unreal-plugin.zip)
   into `Plugins`, beside `Plugins/Purr`, and open the editor again.
4. Sign in under **Tools > PurrNet > PurrNet Packages**, as a member of the project.
5. Package your game again: one you packaged before has no project. Packaging registers each build with your project.

The public key is safe in your game. Never put a secret key (`sk_`) there.
:::

## On a build machine

Nobody is signed in there. Set `PURR_CONSENSUS_PUBLISHER_TOKEN` to the token on your project's **Relay** page, and keep
it out of the game and the repository.
