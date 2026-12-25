<!-- Written by the framework's docs tool from its shared page share-link.md: edit that page and write it again, not this file. -->

# A link anyone can play

A web build of your game can be online with one command and no account. You get a link, and whoever opens it plays in
their browser. Rooms work there too, so it is the quickest way to play with friends or viewers.

## Publish it

A project from `npm create purr` does it all with `npm run share`: it builds the page, publishes it and prints the link.
In any other project:

1. Run `npm run build`. The page is in `dist`.
2. Save [publish-game.mjs](https://purrnet.dev/publish-game.mjs) beside your project. The script
   runs on [Node.js](https://nodejs.org) 18 or newer and needs nothing else.
3. Publish the folder that has `index.html` in it:

   `node publish-game.mjs "<build folder>" --title "My game"`

It prints the link to send, `https://<your game>.purrgames.dev/`. Publishing the same folder again updates the same
link. The script leaves a `.purrnet-web-game-...json` file beside the folder, which is what lets you update the game:
keep it, and don't commit it.

One network can have five temporary games. Past that, a new one is refused: publish from the folder of a game you have
to update it, or give one a project ([below](#temporary-or-your-projects)), and it no longer counts.

An AI assistant can run these steps for you. One connected to PurrNet's MCP server, `https://purrnet.dev/api/mcp`, also
has a tool for it, `publish_web_game`.

## Invite people into your room

Add `?join=` and the room's code to the link: `https://<your game>.purrgames.dev/?join=K7QF2M`. Whoever opens it is in
that room as the game starts, with nothing to type and no code to write for it.

The plain link starts a match of the visitor's own. To have chat play with you, open a room first and send the link with
its code. A test room ends after an hour of play: open another and send its link.

The **Invite** button of a project from `npm create purr` opens the room and copies this link. It is `src/invite.ts`,
which works with any renderer, so copy it into a project of your own.

If your page asks for something first, such as a name, use another word in the link (`?invite=K7QF2M`), read it from
`location.search`, and call `Session.join(code)` once the player is ready.

## Temporary, or your project's

| | Temporary link | A project's game |
|---|---|---|
| Account | None | A free PurrNet project |
| Stays up | Until nobody has played it for 7 days | Until you delete it |
| Rooms | Test rooms, with no project linked. Each lasts up to an hour of play | Your project's rooms |

- **Test rooms are for temporary links.** A build with no project linked has no Consensus rooms anywhere else: not on
  another site, on desktop or on a phone. Before you release, link a free project and build again
  ([Playing together with Consensus](consensus.md)).
- **To keep a temporary game**, open the second link the script printed and pick a project. The game's link stays the
  same. Then link that project in your game, build it and publish it again: a project's game needs its project's rooms.
