<!-- Written by the framework's docs tool from its shared page link-project.md: edit that page and write it again, not this file. -->

# Link your PurrNet project

A PurrNet project is your game on [purrnet.dev](https://purrnet.dev). It's free. Its rooms, players and matches show on
its dashboard.

**While you play from the editor, you don't need one.** A built game does: without a project it can't open or join
[Consensus rooms](consensus.md), except in a web build published to a [temporary link](share-link.md).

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

## On a build machine

Nobody is signed in there. Set `PURR_CONSENSUS_PUBLISHER_TOKEN` to the token on your project's **Relay** page, and keep
it out of the game and the repository.
