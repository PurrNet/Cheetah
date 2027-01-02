#pragma once

#include "CoreMinimal.h"
#include "InputActionValue.h"

/** How long a test waits for a match in Play. The seconds count again from when it plays: the frame before builds it, which can take over a minute. */
struct FPurrPatience
{
	double Seconds = 60;
	double Until = 0;
	bool bPlayed = false;

	bool IsOver(bool bPlays)
	{
		if (!Until || (bPlays && !bPlayed))
		{
			Until = FPlatformTime::Seconds() + Seconds;
		}
		bPlayed |= bPlays;
		return FPlatformTime::Seconds() >= Until;
	}
};

/** One check of the test's, said on a line run.mjs reads. */
void Check(bool bOk, const TCHAR* What);

/** The plugin's fetch of purr from tools/fetch_conformance.mjs's server, whose description (its info) is in the file. */
void CheckFetch(const FString& ServerFile);

/** Who joins, with an Unreal on each side: RoomFile has the room's code from the first to the second. */
void CheckHost(class UPurrMatch* Match, const FString& Folder, const FString& RoomFile);
void CheckJoin(class UPurrMatch* Match, const FString& Folder, const FString& RoomFile);

/** The project's authenticator beside a dedicated server for Play: this editor's program with no window, asked by the server. */
void CheckServerAuth(class UPurrMatch* Match, class UWorld* World);

/** A match that hides something from the one that joins it: RoomFile has the room's code from the first to the second. */
void CheckSecrets(class UGameInstance* Game, class UWorld* World, const FString& RoomFile, bool bJoins);

/** A Consensus room whose build this editor registers: RoomFile gets its code, for the native bridge to join by. */
void CheckRooms(class UPurrMatch* Match, const FString& Folder, const FString& RoomFile);

/** -Play: a level and the project's own C++ built and played, as Play does. */
void CheckPlay(class UGameInstance* Game, class UWorld* World);

/** An Animation Blueprint the match plays, held to what Unreal's own animation does with it. */
void CheckAnimators(class UPurrMatch* Match, class UWorld* World);

/** Animations' curves and Notify States that the match reads and hears, held to Unreal's own (PurrAnimCurvesTest.cpp). */
void CheckAnimCurves(class UPurrMatch* Match, class UWorld* World);

/** A Blueprint's functions given one variable by two names, or another Actor's, held to Unreal's own run of the same graphs. */
void CheckTwoNames(class UPurrMatch* Match, class UWorld* World);

/** A Blueprint's timers, held to Unreal's own, and how long an Actor lasts. */
void CheckTimers(class UPurrMatch* Match, class UWorld* World);

/** Actors the match attaches to others, attached in Unreal too. */
void CheckAttached(class UPurrMatch* Match, class UWorld* World);

/** Actors of the level whose class isn't simulated, that a simulated one points at. */
void CheckPlains(class UPurrMatch* Match, class UWorld* World);

/** What a character and a radial force push in the match, held to Unreal's own character. */
void CheckForces(class UPurrMatch* Match, class UWorld* World);
void CheckMotors(class UPurrMatch* Match, class UWorld* World);

/** Physics Constraints that code holds, drives and breaks, held to Unreal's own run of the same C++, and a graph's. */
void CheckConstraints(class UPurrMatch* Match, class UWorld* World);

/** Set Collision Enabled of one component, by C++ and by a graph, and what this machine shows of it. */
void CheckColliders(class UPurrMatch* Match, class UWorld* World);
void CheckSizes(class UPurrMatch* Match, class UWorld* World);

/** Where an Actor's components are, asked and said by C++ and by a graph, and what this machine shows of it. */
void CheckPlaces(class UPurrMatch* Match, class UWorld* World);

void CheckColumns(class UPurrMatch* Match, class UWorld* World);

/** What is shown between two ticks, and what of an array or a map isn't. */
void CheckGlides(class UPurrMatch* Match, class UWorld* World);

/** Colors kept, sent, commanded and shown, and Blueprint's nodes of them. */
void CheckColors(class UPurrMatch* Match, class UWorld* World);

/** Interfaces: what the match has in a pointer to one, held to Unreal's own run of the same C++. */
void CheckInterfaces(class UPurrMatch* Match, class UWorld* World);

/** ...and those drawn in Blueprints, with what a child Blueprint overrides. */
void CheckAnswers(class UPurrMatch* Match, class UWorld* World);

/** What a Blueprint's function changes in what it's given by reference. */
void CheckReferences(class UPurrMatch* Match, class UWorld* World);

/** An Actor's tags, FNames and Unreal's own ways to find Actors, in C++ and in a graph. */
void CheckTags(class UPurrMatch* Match, class UWorld* World);

/** Purr Player Spawners of a level: at its Player Starts, at points of their own, and one with no class. */
void CheckSpawner(class UPurrMatch* Match, class UWorld* World);

/** A 2D project's bodies stay in its plane, on ground that is a sprite's collision. */
void CheckPlanes(class UPurrMatch* Match, class UWorld* World);

/** Structs and enums made in the editor, in a graph. */
void CheckTypes(class UPurrMatch* Match, class UWorld* World);
/** ...and a structure as an event and as the player's input. */
void CheckMadeEvents(class UPurrMatch* Match, class UWorld* World);

/** What the build makes of a Blueprint's Should Predict (PurrFiltersTest.cpp). */
void CheckFilterGraphs(class UPurrMatch* Match, class UWorld* World);

/** What the match comes to: set and read by nodes and by C++, while it runs and once it's over (PurrResultTest.cpp). Made: one that is a structure made in the editor. */
void CheckResult(class UPurrMatch* Match, class UWorld* World);
void CheckMadeResult(class UPurrMatch* Match, class UWorld* World);

/** Data assets the match reads, held to Unreal's own run of the same C++, and in a graph. */
void CheckAssets(class UPurrMatch* Match, class UWorld* World);

/** Data Tables: C++ held to Unreal's own run of it, a graph, and what a large one costs a build. */
void CheckTables(class UPurrMatch* Match, class UWorld* World);

/** Curves in the match, held to Unreal's own at the same times, and in a graph. */
void CheckCurves(class UPurrMatch* Match, class UWorld* World);

/** Paths over the ground of a level's Nav Mesh Bounds Volumes, held to Unreal's own, and in a graph. */
void CheckNavigation(class UPurrMatch* Match, class UWorld* World);

/** Characters that go around each other, by their Details, a graph and C++. */
void CheckAvoidance(class UPurrMatch* Match, class UWorld* World);

/** What cuts the NavMesh as the match goes: Dynamic Obstacles, Nav Modifiers, what's solid, and code's own. */
void CheckObstacles(class UPurrMatch* Match, class UWorld* World);

/** Navigation links: Nav Link Proxies and components, smart ones that code switches and hears of, and code's own. */
void CheckLinks(class UPurrMatch* Match, class UWorld* World);

/** A Blueprint's Timelines, held to Unreal's own of the same graph, and what its events read of one another. */
void CheckTimelines(class UPurrMatch* Match, class UWorld* World);

/** Macros, collapsed graphs, MultiGate and function libraries in a simulated graph. */
void CheckMacros(class UPurrMatch* Match, class UWorld* World);

/** What a graph reads of a loop once it's over, and functions with a path to no Return Node (PurrSearchTest.cpp). */
void CheckSearches(class UPurrMatch* Match, class UWorld* World);

/** A loop of a graph that never ends: the match is over, and its node says why. */
void CheckEndless(class UPurrMatch* Match, class UWorld* World);

/** A save from before an update of the level: each of its Actors by its name (PurrOldSaveTest.cpp). */
void CheckOldSave(class UPurrMatch* Match, class UWorld* World);

/** Every math node a simulated graph may have, held to Unreal's own function. */
void CheckNodes(class UPurrMatch* Match, class UWorld* World);

/** Every setting Unreal's Details have for what the match plays: it's the match's, or said to do nothing there (PurrSettingsTest.cpp). */
void CheckSettings(class UWorld* World);

/** ...and for an Animation Blueprint, its animations and the mesh that plays them (PurrAnimSettingsTest.cpp). */
void CheckAnimSettings(class UWorld* World);

/** What a Blueprint's Event Tick may not do to the match, said on its nodes. */
void CheckEventGraphs(class UWorld* World);
void CheckPlainGraphs(class UWorld* World);

/** A node the match would do without is an error on it, whatever lost it. */
void CheckLostNodes(class UWorld* World);

/** What this machine asks of its match, and Blueprints that only a level it goes to has (PurrSessionTest.cpp). */
void CheckNextLevels(class UPurrMatch* Match, class UWorld* World);
void CheckStartAgain(class UPurrMatch* Match, class UWorld* World);
void CheckShortcuts(class UPurrMatch* Match, class UWorld* World);
void CheckLeftOut();
void CheckKilled(class UWorld* World);

/** What the plugin's telemetry sends, and where it sends nothing (PurrTelemetryTest.cpp). */
void CheckTelemetry();

/** Keeps the telemetry this process would have sent, for as long as it's there. */
struct FPurrSent
{
	TArray<FString> Events;
	FPurrSent();
	~FPurrSent();
	bool IsOnly(const TCHAR* Transport, int32 Players) const { return AreAll(Transport, Players, 1); }
	bool AreAll(const TCHAR* Transport, int32 Players, int32 Matches) const;

private:
	TFunction<bool()> Allowed;
	TFunction<void(const FString&)> Send;
};

/** Packets beside the match: what one holds, who hears it, and Blueprint's nodes (PurrPacketsTest.cpp). */
void CheckPackets(class UPurrMatch* Match, class UWorld* World);

/** The PurrNet Packages window's work, against the site $PURRNET_API names. */
void CheckPackages();

/** The level streams/Streamer.cpp streams, /Game/PurrLevels/Rooms with one AStreamed, saved before anything is built. */
void SaveStreamedLevel();

/** An Input Action made here as the Content Browser would: actions/Pilot.cpp names one, /Game/Input/IA_Lift. */
class UInputAction* TestAction(const TCHAR* Name, EInputActionValueType Type);

/** ...and Blueprints' simulated graphs. Only: some of the checks after the first, by name. Share: a part of them all, 2/3 (CheckAlso). */
void CheckBlueprints(class UGameInstance* Game, class UWorld* World, const FString& Only, const FString& Share);
