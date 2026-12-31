---
title: Who may join a match
features: [authentication]
---

Out of the box anyone who has your game can join a match. To let in only people you know (a Steam account, a login, a
password), write one class with two halves. The **joining machine** makes a proof, and the **machine that hosts** checks
it and returns the player's account, or why they can't join.

:::unity
That takes a machine that hosts, and rooms have none by default. Set **Project Settings > PurrNet Cheetah > Hosting
Mode** to **Player Hosted**, or run a [dedicated server](network.md#dedicated-servers).

Name your class with the `Settings` line below, or leave that line out and pick the class in **Project Settings > PurrNet
Cheetah > Match > Authenticator** ([A game's settings](settings.md)).
:::

:::godot godot-csharp
That takes a machine that hosts, and rooms have none by default. Set **Project Settings > Cheetah > Hosting Mode** to
**Player Hosted**, or run a [dedicated server](network.md#dedicated-servers).
:::

:::unreal
That takes a machine that hosts, and rooms have none by default. Set **Project Settings > Plugins > PurrNet Cheetah > Hosting
Mode** to **Player Hosted**, or run a [dedicated server](network.md#dedicated-servers).
:::

:::web
That takes a machine that hosts, and rooms have none by default. Load the page with
`Simulation.load(game, { hosting: "player-hosted" })`, or run a [dedicated server](network.md#dedicated-servers).
:::

```csharp unity project=steam
using System;
using System.Net.Http;
using System.Text.RegularExpressions;
using System.Threading.Tasks;

[assembly: Settings(authenticator = typeof(SteamAuth))]          // once, in any script

public class SteamAuth : MatchAuthenticator<string>
{
    static readonly HttpClient http = new HttpClient();

    // On the machine that joins
    protected override Task<string> GetClientPayload() => SteamTickets.ForWebApi("mygame");

    // On the machine that hosts
    protected override async Task<AuthenticationResult> ValidateClientPayload(string ticket)
    {
        var key = Environment.GetEnvironmentVariable("STEAM_KEY");
        var answer = await http.GetStringAsync("https://api.steampowered.com/ISteamUserAuth/AuthenticateUserTicket/v1/" +
            $"?key={key}&appid=480&identity=mygame&ticket={Uri.EscapeDataString(ticket)}");
        var player = Regex.Match(answer, "\"steamid\":\\s*\"(\\d+)\"");
        return player.Success ? AuthenticationResult.Accept(player.Groups[1].Value) : AuthenticationResult.Deny("Steam didn't recognise you.");
    }
}
```

```gdscript godot file=steam_auth.gd project=steam
class_name SteamAuth
extends MatchAuthenticator


# On the machine that joins
func get_client_payload() -> String:
	var ticket := await SteamTickets.for_web_api("mygame")
	if ticket == "":
		error = "Start Steam, then join."    # what the player reads
	return ticket


# On the machine that hosts
func validate_client_payload(ticket: String) -> AuthenticationResult:
	var http := HTTPRequest.new()
	(Engine.get_main_loop() as SceneTree).root.add_child(http)
	http.request("https://api.steampowered.com/ISteamUserAuth/AuthenticateUserTicket/v1/?key=%s&appid=480&identity=mygame&ticket=%s"
			% [OS.get_environment("STEAM_KEY"), ticket.uri_encode()])
	var answer: Array = await http.request_completed
	http.queue_free()
	var found := RegEx.create_from_string("\"steamid\":\\s*\"(\\d+)\"").search((answer[3] as PackedByteArray).get_string_from_utf8())
	return AuthenticationResult.accept(found.get_string(1)) if found else AuthenticationResult.deny("Steam didn't recognise you.")
```

```csharp godot-csharp project=steam
using System;
using System.Net.Http;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using PurrNet.Cheetah;

[assembly: Settings(authenticator = typeof(SteamAuth))]          // once, in any script

public class SteamAuth : MatchAuthenticator<string>
{
    static readonly HttpClient http = new HttpClient();

    // On the machine that joins
    protected override Task<string> GetClientPayload() => SteamTickets.ForWebApi("mygame");

    // On the machine that hosts
    protected override async Task<AuthenticationResult> ValidateClientPayload(string ticket)
    {
        var key = System.Environment.GetEnvironmentVariable("STEAM_KEY");
        var answer = await http.GetStringAsync("https://api.steampowered.com/ISteamUserAuth/AuthenticateUserTicket/v1/" +
            $"?key={key}&appid=480&identity=mygame&ticket={Uri.EscapeDataString(ticket)}");
        var player = Regex.Match(answer, "\"steamid\":\\s*\"(\\d+)\"");
        return player.Success ? AuthenticationResult.Accept(player.Groups[1].Value) : AuthenticationResult.Deny("Steam didn't recognise you.");
    }
}
```

```ts web file=auth.ts
import { AuthenticationResult, MatchAuthenticator } from "@purrnet/cheetah";

export class LoginAuth extends MatchAuthenticator<string> {
    // On the page that joins: a browser has no Steam, so your site's own login
    getClientPayload(): string {
        const token = localStorage.getItem("login");
        if (!token) throw new Error("Sign in, then join.");      // what the player reads
        return token;
    }

    // On the machine that hosts
    async validateClientPayload(token: string): Promise<AuthenticationResult> {
        const answer = await fetch("https://login.example.com/me", { headers: { authorization: `Bearer ${token}` } });
        if (!answer.ok) return AuthenticationResult.deny("Sign in again.");
        return AuthenticationResult.accept((await answer.json()).id);
    }
}
```

```csharp unity support project=steam
public static class SteamTickets
{
    public static System.Threading.Tasks.Task<string> ForWebApi(string identity) => System.Threading.Tasks.Task.FromResult(identity);
}
```

```gdscript godot support file=steam_tickets.gd project=steam
class_name SteamTickets
extends RefCounted


static func for_web_api(identity: String) -> String:
	await (Engine.get_main_loop() as SceneTree).process_frame
	return identity
```

```csharp godot-csharp support project=steam
public static class SteamTickets
{
    public static System.Threading.Tasks.Task<string> ForWebApi(string identity) => System.Threading.Tasks.Task.FromResult(identity);
}
```

```cpp unreal file=SteamAuth.h project=steam
#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Internationalization/Regex.h"
#include "MatchAuthenticator.h"
#include "SteamAuth.generated.h"

UCLASS()
class USteamAuth : public UMatchAuthenticator
{
	GENERATED_BODY()

	// On the machine that joins
	virtual void GetClientPayload_Implementation() override
	{
		SteamTickets::ForWebApi(TEXT("mygame"), [this](const FString& Ticket) { SendPayload(Ticket); });
	}

	// On the machine that hosts
	virtual void ValidateClientPayload_Implementation(const FString& Ticket, FJoiningPlayer Player) override
	{
		const FString Key = FPlatformMisc::GetEnvironmentVariable(TEXT("STEAM_KEY"));
		auto Request = FHttpModule::Get().CreateRequest();
		Request->SetURL(FString::Printf(TEXT("https://api.steampowered.com/ISteamUserAuth/AuthenticateUserTicket/v1/")
			TEXT("?key=%s&appid=480&identity=mygame&ticket=%s"), *Key, *FGenericPlatformHttp::UrlEncode(Ticket)));
		Request->OnProcessRequestComplete().BindWeakLambda(this, [this, Player](FHttpRequestPtr, FHttpResponsePtr Answer, bool bAnswered)
		{
			FRegexMatcher Id(FRegexPattern(TEXT("\"steamid\":\\s*\"(\\d+)\"")), bAnswered ? Answer->GetContentAsString() : FString());
			if (Id.FindNext()) Accept(Player, Id.GetCaptureGroup(1));
			else Deny(Player, TEXT("Steam didn't recognise you."));
		});
		Request->ProcessRequest();
	}
};
```

```cpp unreal support file=SteamTickets.h project=steam
#pragma once

#include "CoreMinimal.h"

struct SteamTickets
{
	static void ForWebApi(const FString& Service, TFunction<void(const FString& Ticket)> Then);
};
```

:::unity
`SteamTickets.ForWebApi` is yours: with Facepunch.Steamworks it's `SteamUser.GetAuthTicketForWebApiAsync(identity)`, and
its bytes as hexadecimal text. A thrown exception ends the join, and its message is what the player reads.
:::

:::godot
Name the script in **Project Settings > Cheetah > Authenticator** (`cheetah/authenticator="res://steam_auth.gd"`).
`SteamTickets.for_web_api` is yours: with GodotSteam it's `Steam.getAuthTicketForWebApi(identity)` and the signal that
answers it.
:::

:::godot-csharp
`SteamTickets.ForWebApi` is yours: with Facepunch.Steamworks it's `SteamUser.GetAuthTicketForWebApiAsync(identity)`, and
its bytes as hexadecimal text. A thrown exception ends the join, and its message is what the player reads.
:::

:::unreal
Name the class in **Project Settings > Plugins > PurrNet Cheetah > Authenticator**, and add `"HTTP"` to the modules in your
`.Build.cs`. In Blueprint, make a class under **Match Authenticator** with the events **Get Client Payload** and **Validate
Client Payload**, which answer with the nodes **Send Payload**, **Fail Payload**, **Accept** and **Deny**.

`SteamTickets::ForWebApi` is yours. With Unreal's Online Subsystem Steam plugin it's
`GetLinkedAccountAuthToken(0, TEXT("WebAPI:mygame"), ...)` of the subsystem's `GetIdentityInterface()`, whose delegate gets the
ticket in `TokenString`.
:::

:::web
Name the module in `vite.config.ts`:

```ts web fragment
export default defineConfig({ plugins: [purr({ authenticator: "./src/auth.ts" })] });
```
:::

You join matches the same way as before. The proof is sent for you, and a player is in the match only once the check
accepts them.

- **The account is who the player is.** It must be unique to the player and never change, like a Steam ID. Someone who
  returns with the same account gets the same player ID while the match still holds their slot.
- **Don't trust the proof** until you've checked it. Anyone can send anything.
- **Each half may take its time**, up to 30 seconds. The proof is up to 4,096 bytes, and travels encrypted.
- If the check throws, the player is refused and the error is in the host's log.
- When you open a room with an authenticator, your own player makes a proof and your game checks it locally
  before anyone can join. If refused, you hear a denied disconnect with the reason. A match you were playing alone
  keeps running and you can try again. Without an authenticator, opening skips this step.
- A match your machine [runs with no player of its own](network.md#what-starts-a-match) opens without that check. Your
  player is checked if you join it from the same machine, and the match goes on whatever the answer is.

:::unity
On a `NetworkManager` it's Lion that asks, before it gives the player a `PlayerID`. The package gives the manager this
check by itself, unless you put an authenticator of your own on it. There the host's own player is asked too.
:::

## Recovering a player after host migration

Opening binds the original host's verified account to their existing player. After migration, the new host
checks every returning player's proof again, including the original host's. The same verified account gets
the same player ID, even on a fresh machine, while the last handover still holds that slot.

For example, Ana opens a room as player 1 and Ben joins as player 2. Ana loses her connection.
Ben takes over as player 2. Ana rejoins the same room and presents fresh proof for the same account.
She gets player 1 back if the slot is still hers. Ben remains the host.

Check the game's state separately from the player number. If your leave handler destroyed Ana's
character and cleared her basket, getting player 1 back won't restore either. In a migration test,
give Ana a distinctive item before the disconnect. Check both her ID and the item when she returns.

## When a player number is reused

Cheetah gives a new arrival an unused slot first. Once all slots have been used, it can give away
the eligible slot whose player has been away longest. There is no minimum hold time. In a three-player
room, if player 3 leaves and a fourth account joins, that account can become player 3 immediately.
The old cookie no longer identifies that slot.

A [Consensus room](consensus.md) does the same, but keeps the slot of a player whose connection was lost for two minutes.
Whoever comes back after somebody else got their slot joins as someone new, with another number.

- On leave, release the player's reservations and remove private inventory and permissions attached to
  the player number. The fourth account's join has {{rejoined}} false, so create a fresh player record
  there ([A player who comes back](events.md#a-player-who-comes-back)). Keep shared progress, like the ferry's
  cargo and route, on the match.
- For progress that belongs to a person across connections, use trusted storage keyed by a verified
  account. The join tells the simulation a player number, and whether its player was in this match before,
  but not their account. Neither a shared password nor a token stored in public match state proves ownership.

## When the same account joins twice

In a match hosted by Cheetah, the host checks the proof **before checking for a free player slot**. A new account
can pass your check and still hear `Full`. Build the roster from player join and leave events, keyed by player ID.
The order in which proofs pass doesn't tell you which player ID each account will get.

The current host keeps their player. A remote attempt to take that slot is denied.
For a guest, if you accept the same account on a second connection while the first is playing, the second takes over the same
player, even in a full match. The match sees no leave or join event for that switch. The host sends the old
connection a kick with the message “Your account joined this match from another connection.” If that packet
doesn't arrive, the old connection can still time out.

To keep the first connection instead, have your login service enforce one active login and deny a second one
in your check. Allow the original login to reconnect. Avoid marking an account as playing just because its
proof passed.

## What the host can see

The check runs on the machine that hosts. **When a player hosts, they have your check's code and everything in it**, so a
key that must stay secret (Steam's publisher key above) belongs on a server you run. Set it in the server's environment,
and never write it in the script. For matches that players host, use a check that needs no key.

The check runs inside the host's game, so it can read what the game holds: a room password the host typed, for one.
Each machine keeps an id of its own as the account, and the joining machine sends it with the password it was given:

:::unity godot godot-csharp web unreal
```csharp unity project=password
using System;
using System.Threading.Tasks;
using UnityEngine;

[assembly: Settings(authenticator = typeof(RoomPassword))]          // once, in any script

public class Entry
{
    public string player;      // this machine's own id
    public string password;    // what the player typed to join
}

public class RoomPassword : MatchAuthenticator<Entry>
{
    public static string password = "";    // your menu sets it: the room's on the host, the one typed on a joining machine

    // On the machine that joins
    protected override Task<Entry> GetClientPayload()
    {
        if (!PlayerPrefs.HasKey("player")) PlayerPrefs.SetString("player", Guid.NewGuid().ToString());
        return Task.FromResult(new Entry { player = PlayerPrefs.GetString("player"), password = password });
    }

    // On the machine that hosts: the player's game, with the password they gave the room
    protected override Task<AuthenticationResult> ValidateClientPayload(Entry entry) =>
        Task.FromResult(!string.IsNullOrEmpty(entry.player) && entry.password == password
            ? AuthenticationResult.Accept(entry.player)
            : AuthenticationResult.Deny("Wrong password."));
}
```

```gdscript godot file=room_password.gd project=password
class_name RoomPassword
extends MatchAuthenticator

static var password := ""    # your menu sets it: the room's on the host, the one typed on a joining machine


# On the machine that joins
func get_client_payload() -> String:
	var saved := ConfigFile.new()
	saved.load("user://player.cfg")
	if not saved.has_section_key("player", "id"):
		saved.set_value("player", "id", "%08x%08x" % [randi(), randi()])
		saved.save("user://player.cfg")
	return JSON.stringify({ "player": saved.get_value("player", "id"), "password": password })


# On the machine that hosts: the player's game, with the password they gave the room
func validate_client_payload(payload: String) -> AuthenticationResult:
	var entry = JSON.parse_string(payload)
	if entry is Dictionary and entry.get("player") is String and entry.player != "" and entry.get("password") == password:
		return AuthenticationResult.accept(entry.player)
	return AuthenticationResult.deny("Wrong password.")
```

```csharp godot-csharp project=password
using System;
using System.Threading.Tasks;
using Godot;
using PurrNet.Cheetah;

[assembly: Settings(authenticator = typeof(RoomPassword))]          // once, in any script

public class Entry
{
    public string player;      // this machine's own id
    public string password;    // what the player typed to join
}

public class RoomPassword : MatchAuthenticator<Entry>
{
    public static string password = "";    // your menu sets it: the room's on the host, the one typed on a joining machine

    // On the machine that joins
    protected override Task<Entry> GetClientPayload()
    {
        var saved = new ConfigFile();
        saved.Load("user://player.cfg");
        if (!saved.HasSectionKey("player", "id"))
        {
            saved.SetValue("player", "id", Guid.NewGuid().ToString());
            saved.Save("user://player.cfg");
        }
        return Task.FromResult(new Entry { player = saved.GetValue("player", "id").AsString(), password = password });
    }

    // On the machine that hosts: the player's game, with the password they gave the room
    protected override Task<AuthenticationResult> ValidateClientPayload(Entry entry) =>
        Task.FromResult(!string.IsNullOrEmpty(entry.player) && entry.password == password
            ? AuthenticationResult.Accept(entry.player)
            : AuthenticationResult.Deny("Wrong password."));
}
```

```ts web file=auth.ts project=password
import { AuthenticationResult, MatchAuthenticator } from "@purrnet/cheetah";

// Your menu sets it: the room's on the host, the one typed on a joining page
export const room = { password: "" };

interface Entry {
    player: string;      // this browser's own id
    password: string;    // what the player typed to join
}

export class RoomPassword extends MatchAuthenticator<Entry> {
    // On the page that joins
    getClientPayload(): Entry {
        let player = localStorage.getItem("player");
        if (!player) localStorage.setItem("player", (player = crypto.randomUUID()));
        return { player, password: room.password };
    }

    // On the machine that hosts: the player's page, with the password they gave the room
    validateClientPayload(entry: Entry): AuthenticationResult {
        return typeof entry?.player === "string" && entry.player !== "" && entry.password === room.password
            ? AuthenticationResult.accept(entry.player)
            : AuthenticationResult.deny("Wrong password.");
    }
}
```

```cpp unreal file=RoomPassword.h project=password
#pragma once

#include "CoreMinimal.h"
#include "MatchAuthenticator.h"
#include "Misc/ConfigCacheIni.h"
#include "RoomPassword.generated.h"

UCLASS()
class URoomPassword : public UMatchAuthenticator
{
	GENERATED_BODY()

public:
	static inline FString Password;    // your menu sets it: the room's on the host, the one typed on a joining machine

	// On the machine that joins: its own id, a space and the password
	virtual void GetClientPayload_Implementation() override
	{
		FString Id;
		if (!GConfig->GetString(TEXT("Player"), TEXT("Id"), Id, GGameUserSettingsIni))
		{
			Id = FGuid::NewGuid().ToString();
			GConfig->SetString(TEXT("Player"), TEXT("Id"), *Id, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		SendPayload(Id + TEXT(" ") + Password);
	}

	// On the machine that hosts: the player's game, with the password they gave the room
	virtual void ValidateClientPayload_Implementation(const FString& Payload, FJoiningPlayer Player) override
	{
		FString Id, Typed;
		const bool bKnows = Payload.Split(TEXT(" "), &Id, &Typed) && !Id.IsEmpty() && Typed.Equals(Password);    // == ignores case
		if (bKnows) Accept(Player, Id);
		else Deny(Player, TEXT("Wrong password."));
	}
};
```
:::

- The password travels encrypted to the host alone.
- The password proves only that someone knows the password. Anyone who also knows another player's id can
  take over that player's live connection. For verified identity, use the account returned by a trusted login service.

:::web
Tabs on the same origin normally share `localStorage`, so they send the same id here. Test separate players in
separate browser profiles. An invite URL with `?join=` starts the join during `Simulation.load`. Set the password
and register `Session.onDisconnected` before loading. The invite already calls for a join, so skip `Session.join`.
:::


:::unity
On a player host, `ValidateClientPayload` runs on the game's main thread, between frames, as a coroutine would. It may
read the game's objects and call Unity, but a check that waits for something should `await` it, as a blocking call
stops the game's frames until it returns.
:::

:::unreal
On a player host, `ValidateClientPayload` runs on the game thread, between frames. It may read the game's Actors and widgets. To
wait for something, return and call `Accept` or `Deny` later, as from a request's callback: a call that blocks stops the
game's frames until it returns.
:::

## On a dedicated server

A dedicated server runs the same class. It has no engine in it, so the build puts a small program beside it that does, and
the server starts that program by itself:
```
my-server(.exe)
my-server.auth/            the program: ship it with the server
my-server.authenticator    names it
```

:::unity godot godot-csharp web
A server built for Linux has Linux' own program beside it, whatever system you build on: the first build downloads it
once. On the Linux machine, `chmod +x my-server` is still all you do.
:::

The build starts your check once and waits until it can answer. One that can't start is a warning that says why: if it only
needs what the server's own machine has (a secret, for example), it starts there. A server whose check can't start on its own
machine says why and lets nobody in.

Environment variables you give the server reach your check. A server built without an authenticator says so and stops,
unless you start the executable with `--anonymous` to let anyone in.
:::web
The [web launcher](network.md) adds this flag automatically when there is no authenticator.
Omit it from `npx purr-server run`.
:::

:::unity
The program is .NET (about 72 MB), with no Unity in it. The build refuses a check that calls `UnityEngine` and names the
line (`PCS1100`). `GetClientPayload` may call anything, as it only runs in the game. Code under `#if UNITY_SERVER` is
only in the server's copy, so no player's build carries it.
On Linux, a check that asks a web service needs the machine's OpenSSL and certificates. Ubuntu and Debian servers have them;
in a bare container, `apt-get install openssl ca-certificates`.
:::

:::godot
The program is a copy of the Godot that builds (about 170 MB), running your script with no window, with the project's
autoloads. It gets the scripts your authenticator names by class or by a literal path. A file it only finds by a path
made at run time isn't copied. A Godot with .NET can't be copied this way: write the authenticator in C# there.
:::

:::godot-csharp
The program is .NET (about 72 MB), with no Godot in it. The build refuses a check that calls `Godot` and names the line
(`PCS1100`). `GetClientPayload` may call anything, as it only runs in the game.
On Linux, a check that asks a web service needs the machine's OpenSSL and certificates. Ubuntu and Debian servers have them;
in a bare container, `apt-get install openssl ca-certificates`.
:::

:::unreal
For packaged games the program is your project, packaged with no level in it (about 350 MB, and as long as packaging the
game takes). Unreal does it as the editor goes on, and says when it's done. A server for **Play in the Editor** starts your
editor's own program with no window instead, so it has no `.auth` folder and runs on this machine only.

It's your game's own Game Instance with no level open, so its subsystems, HTTP requests and timers work. An asset is there if
your class names it in its code or its defaults. A Shipping build logs nothing, so set `bUseLoggingInShipping = true;` in your
`.Target.cs` to read your class's log in the server's output.

For a Linux server built on Windows, your Unreal needs to package for Linux: Epic's
[cross-compile toolchain](https://dev.epicgames.com/documentation/en-us/unreal-engine/linux-development-requirements-for-unreal-engine)
and Linux in the launcher's options for your engine. The build can't start a Linux program on Windows, so start that server once
before you ship it. Without them the server is built with a warning, and you can give it a
program of your own that makes the same check, in any language:

```
my-server --port 7777 --authenticator "node check.mjs"
```

The server starts it and writes a line to its standard input for each player that joins, `check <id> <the payload in base64>`.
The program answers with a line on its standard output: `purr-auth accept <id> <the account in base64>`,
`purr-auth deny <id> <what the player reads, in base64>`, or `purr-auth fail <id> ` when the check itself broke: the player
reads that the server couldn't check them. Anything else it prints is in the server's log.
:::

:::web
The program is Node (about 90 MB) and your module as one file. `npx purr-server build` reads the authenticator from
`vite.config.ts`. There's no page there, so keep `window` and `document` inside `getClientPayload`. Code under
`if (import.meta.env.SSR)` is only in the server's copy, so a page never carries it.
:::

## Show why a join failed

When a machine leaves a match, is removed from one or can't join one, you can show why. This hears all of them, whenever they
happen. For the join you are making, you can also await it: [Know how a join went](network.md#know-how-a-join-went).

```csharp unity project=heard
using PurrNet.Cheetah;
using UnityEngine;

public class Menu : MonoBehaviour
{
    public UnityEngine.UI.Text why;

    void OnEnable() => Session.Disconnected += Gone;
    void OnDisable() => Session.Disconnected -= Gone;

    void Gone(DisconnectReason reason, string message)
    {
        if (reason == DisconnectReason.Denied) why.text = message;    // "Steam didn't recognise you."
    }
}
```

```gdscript godot file=lobby.gd project=heard
extends Control


func _ready() -> void:
	Session.disconnected.connect(func(reason: Session.Reason, message: String) -> void:
		if reason == Session.Reason.DENIED:
			($Why as Label).text = message    # "Steam didn't recognise you."
		elif reason == Session.Reason.FULL or reason == Session.Reason.CLOSED:
			($Why as Label).text = message
			Session.start())    # Refused leaves you in no match: this menu plays alone then
```

```csharp godot-csharp project=heard
using Godot;
using PurrNet.Cheetah;

public partial class Menu : Control
{
    public override void _Ready() => Session.Disconnected += Gone;
    public override void _ExitTree() => Session.Disconnected -= Gone;

    void Gone(DisconnectReason reason, string message)
    {
        GetNode<Label>("Why").Text = message;
        if (reason == DisconnectReason.Full || reason == DisconnectReason.Closed)
            Session.Start();    // Refused leaves you in no match: this menu plays alone then
    }
}
```

```ts web file=lobby.ts
import { Session } from "@purrnet/cheetah";

Session.onDisconnected(({ reason, message }) => {
    if (reason === "denied") document.querySelector("#why")!.textContent = message;    // "Sign in again."
});
```

```cpp unreal file=MenuWidget.h project=heard
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "PurrMatch.h"
#include "MenuWidget.generated.h"

UCLASS()
class UMenuWidget : public UUserWidget
{
	GENERATED_BODY()

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> Why;

	virtual void NativeConstruct() override
	{
		Super::NativeConstruct();
		GetGameInstance()->GetSubsystem<UPurrMatch>()->OnDisconnected.AddUniqueDynamic(this, &UMenuWidget::Gone);
	}

	UFUNCTION()
	void Gone(EPurrDisconnectReason Reason, const FString& Message)
	{
		if (Reason == EPurrDisconnectReason::Denied) Why->SetText(FText::FromString(Message));    // "Steam didn't recognise you."
	}
};
```

:::unity
A simulated class may hear it as an event of the match's kind too, in a static method:
`[On<Events.Disconnected>, Local] static void Gone(Events.Disconnected gone)`, with `gone.reason` and `gone.message`.
It can [keep them in a `[Local]` static field](refused-join.md) for a menu's script.
:::

:::godot-csharp
A simulated class may hear it as an event of the match's kind too, in a static method:
`[On<Events.Disconnected>, Local] static void Gone(Events.Disconnected gone)`, with `gone.Reason` and `gone.Message`.
It can [keep them in a `[Local]` static field](refused-join.md) for a menu's script.
:::

:::unreal
In Blueprint, get the **Purr Match** subsystem and use **Bind Event to On Disconnected**.
:::

| C#, C++ | GDScript | TypeScript | What happened |
|---|---|---|---|
| `Left` | `LEFT` | `"left"` | This machine left |
| `TimedOut` | `TIMED_OUT` | `"timed-out"` | The host never answered, or stopped. `message` says the address and what to check |
| `WrongBuild` | `WRONG_BUILD` | `"wrong-build"` | The host runs another build of the game. `message` says what differs |
| `ServerLeft` | `SERVER_LEFT` | `"server-left"` | The host left |
| `Failed` | `FAILED` | `"failed"` | The match couldn't start or be found |
| `Ended` | `ENDED` | `"ended"` | The match ended for everyone |
| `Kicked`, `Banned` | `KICKED`, `BANNED` | `"kicked"`, `"banned"` | The host removed this player. `message` is what it said |
| `Full` | `FULL` | `"full"` | The match is full |
| `Closed` | `CLOSED` | `"closed"` | The host closed the match to new players |
| `Denied` | `DENIED` | `"denied"` | The check refused the player. `message` is what it said |

Joining, hosting or starting a match ends the one this machine was in with nothing heard: it isn't a disconnect, so a
menu that writes `message` in a label keeps it. Leaving, a kick, a refused join and a failure are heard, with their
reasons, and a join that fails is heard once, as its failure.

## Good to know

- **A guest disappears without leaving.** In a standalone match the host drops a connected guest after
  the game's [timeout](settings.md), five seconds unless you change it, without hearing from it. Leave explicitly for a prompt disconnect. A test that kills a guest
  process should wait for the game's leave handler and allow extra time for the host to process the timeout.

- **One account in one run of the game.** A game that was in a match as one account, and tries that same match as
  another, is denied until the game starts again.
- Only the proof is encrypted on a plain UDP connection, not the match. The check proves the player to the host, and
  doesn't prove the host to the player.
