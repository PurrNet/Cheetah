<!-- Written by the framework's docs tool from its shared page link-project.md: edit that page and write it again, not this file. -->

# Link your PurrNet project

A PurrNet project is your game on [purrnet.dev](https://purrnet.dev). It's free. Its rooms, players and matches show on
its dashboard.

**On the pages of `npm run dev`, you don't need one.** A released page does: without a project it can't open or join
[Consensus rooms](consensus.md), except while it's published to a [temporary link](share-link.md).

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

## On a build machine

Nobody is signed in there. Set `PURR_CONSENSUS_PUBLISHER_TOKEN` to the token on your project's **Relay** page, and keep
it out of the game and the repository.
