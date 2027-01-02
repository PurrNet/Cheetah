// Blueprints whose graphs begin at simulated events, drawn here node by node as the editor would, built and played

#include "AssetRegistry/AssetRegistryModule.h"
#include "BlueprintActionDatabase.h"
#include "BlueprintNodeSpawner.h"
#include "CheetahStatistics.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "PurrActionLimits.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedPlayerInput.h"
#include "InputAction.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDeviceRedirector.h"
#include "GameFramework/PlayerController.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CallParentFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_MakeStruct.h"
#include "K2Node_MatchCommand.h"
#include "K2Node_MatchViewCall.h"
#include "K2Node_MatchEvent.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_MakeArray.h"
#include "K2Node_MakeMap.h"
#include "K2Node_MapForEach.h"
#include "K2Node_Select.h"
#include "K2Node_Self.h"
#include "K2Node_SetForEach.h"
#include "K2Node_StateMachine.h"
#include "K2Node_SwitchEnum.h"
#include "K2Node_SwitchInteger.h"
#include "K2Node_SwitchString.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/BlueprintMapLibrary.h"
#include "Kismet/BlueprintSetLibrary.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "PurrBuild.h"
#include "PurrCamerasTest.h"
#include "PurrDrawing.h"
#include "PurrGraphForms.h"
#include "PurrGround.h"
#include "PurrCharacterMovement.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrSecretsTest.h"
#include "PurrSettings.h"
#include "PurrTestCheck.h"
#include "PurrAnimator.h"
#include "PurrBody.h"
#include "PurrCar.h"
#include "PurrChunkViewer.h"
#include "PurrPlayerSpawner.h"
#include "PurrWheel.h"
#include "MatchAuthenticator.h"
#include "Interfaces/IPluginManager.h"
#include "Styling/ISlateStyle.h"
#include "Styling/SlateIconFinder.h"
#include "Styling/SlateStyleRegistry.h"
#include "actions/Pilot.h"
#include "cars/PedalCar.h"
#include "cells/Cells.h"
#include "channels/Ghost.h"
#include "chunks/Islets.h"
#include "geometry/Island.h"
#include "native-events/Guards.h"
#include "runs/Counter.h"
#include "physics/Crate.h"
#include "rescale/Block.h"
#include "resize/Swell.h"
#include "rewind/Marksman.h"
#include "parts/Parts.h"
#include "streams/Streamer.h"
#include "strings/Scribe.h"
#include "choices/Chooser.h"
#include "colors/Painter.h"
#include "constants/Shop.h"
#include "functions/Trader.h"
#include "library/Abacus.h"
#include "orders/Clerk.h"
#include "lists/Sorter.h"
#include "sums/Sums.h"
#include "wheels/Car.h"
#include "traces/Traces.h"
#include "transforms/Gantry.h"
#include "trees/Sentinels.h"
#include "GameFramework/WorldSettings.h"
#include "Components/BoxComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Engine/LevelStreaming.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "PurrTouch.h"
#include "Landscape.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeProxy.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsConstraintActor.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Editor.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "set-input/Aimer.h"
#include "shared/Fighter.h"
#include "shared-heard/Boxer.h"
#include "shared-parts/Duelist.h"
#include "hero/Hero.h"

namespace
{
	// Every math and text node a simulated graph may use, each into a variable: what purr has none of fails the build
	int32 DrawEvery(FDrawing& On)
	{
		TArray<const UFunction*> Functions;
		for (UClass* Library : { UKismetMathLibrary::StaticClass(), UKismetStringLibrary::StaticClass() })
		{
			for (TFieldIterator<UFunction> It(Library, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				const bool bNothing = It->GetName().EndsWith(TEXT("ObjectObject")) || It->GetName().EndsWith(TEXT("ClassClass")); // Nothing with nothing says no type
				const bool bName = CastField<FNameProperty>(It->GetReturnProperty()) != nullptr; // Only for a node that takes one: no variable of the match's is a Name
				if (!bNothing && !bName && It->GetReturnProperty() && It->HasAnyFunctionFlags(FUNC_BlueprintPure) && (Purr::LibraryForm(It->GetFName()) || Purr::OperatorOf(It->GetName())))
				{
					Functions.Add(*It);
				}
			}
		}
		for (const UFunction* Function : Functions)
		{
			FEdGraphPinType Type;
			GetDefault<S>()->ConvertPropertyToPinType(Function->GetReturnProperty(), Type);
			Type.bIsReference = Type.bIsConst = false;
			FBlueprintEditorUtils::AddMemberVariable(On.Blueprint, *(TEXT("V_") + Function->GetName()), Type);
			for (TFieldIterator<FProperty> It(Function); It; ++It)
			{
				if (It->HasAnyPropertyFlags(CPF_ReferenceParm) && GetDefault<S>()->ConvertPropertyToPinType(*It, Type))
				{
					Type.bIsReference = Type.bIsConst = false;
					FBlueprintEditorUtils::AddMemberVariable(On.Blueprint, *(TEXT("R_") + Function->GetName() + It->GetName()), Type);
				}
			}
		}
		On.Compile();
		UEdGraphNode* Last = On.Event(TEXT("SimulatedTick"));
		for (const UFunction* Function : Functions)
		{
			const FString Name = TEXT("V_") + Function->GetName();
			UEdGraphNode* Set = On.Set(*Name);
			UEdGraphNode* Call = On.Call(Function->GetOwnerClass(), Function->GetFName());
			On.Wire(Call, TEXT("ReturnValue"), Set, *Name);
			for (TFieldIterator<FProperty> It(Function); It; ++It)
			{
				if (It->HasAnyPropertyFlags(CPF_ReferenceParm)) // Those take a wire
				{
					const FString From = TEXT("R_") + Function->GetName() + It->GetName();
					On.Wire(On.Get(*From), *From, Call, *It->GetName());
				}
			}
			On.Then(Last, Set);
			Last = Set;
		}
		return Functions.Num();
	}
}

// The nodes that hear, say and ask: each event by the match and by this machine, and commands from an event of Unreal's
static void CheckTalk(UPurrMatch* Match, UWorld* World)
{
	FDrawing Talk(TEXT("BP_Talk"), ABase::StaticClass());
	TArray<FString> Menu;
	for (UClass* Node : { UK2Node_MatchEvent::StaticClass(), UK2Node_MatchCommand::StaticClass(), UK2Node_MatchViewCall::StaticClass() })
	{
		if (const FBlueprintActionDatabase::FActionList* Actions = FBlueprintActionDatabase::Get().GetAllActions().Find(FObjectKey(Node)))
		{
			for (const UBlueprintNodeSpawner* Action : *Actions)
			{
				Menu.Add(Action->PrimeDefaultUiSpec(Talk.Graph).MenuName.ToString());
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *FString::Join(Menu, TEXT(", ")));
	bool bListed = true;
	for (const TCHAR* Name : { TEXT("On Poke (Simulated)"), TEXT("On Poke (Local)"), TEXT("On Player Joined (Local)"), TEXT("On Shown (Local)"), TEXT("On Hidden (Local)"), TEXT("Match Command"), TEXT("Match View Call"), TEXT("On Chunk Loading (Simulated)"), TEXT("Simulated Tick (Aim Input)") })
	{
		bListed &= Menu.Contains(Name);
	}
	bListed &= !Menu.Contains(TEXT("On Chunk Loading (Local)")); // Who is near a chunk, the match alone knows
	Check(bListed, TEXT("the graph's menu has a node for each event there is to hear, Match Command, and the tick that has the player's input"));
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	for (const TCHAR* Name : { TEXT("Said"), TEXT("Heard"), TEXT("Below"), TEXT("Rang"), TEXT("Here"), TEXT("Sure"), TEXT("Health"), TEXT("Count"), TEXT("Aimed"), TEXT("Volleys"), TEXT("Volleyed") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Talk.Blueprint, Name, Int);
	}
	for (const TCHAR* Name : { TEXT("Back"), TEXT("BackHere") }) // Until a join says otherwise
	{
		FBlueprintEditorUtils::AddMemberVariable(Talk.Blueprint, Name, FDrawing::Type(S::PC_Boolean), TEXT("true"));
	}
	for (const TCHAR* Name : { TEXT("Here"), TEXT("Sure"), TEXT("BackHere") })
	{
		Talk.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Talk.Blueprint, Name)].PropertyFlags |= CPF_Transient;
	}
	FBlueprintEditorUtils::AddMemberVariable(Talk.Blueprint, TEXT("Reason"), FDrawing::Type(S::PC_String));
	FBlueprintEditorUtils::AddMemberVariable(Talk.Blueprint, TEXT("By"), FDrawing::Type(S::PC_Struct, FPlayerID::StaticStruct()));
	Talk.Compile();

	// Simulated Tick: once, a Poke of 2 to itself and a Bell of 5 to all
	UEdGraphNode* Once = Talk.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	UEdGraphNode* None = Talk.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
	Talk.Wire(Talk.Get(TEXT("Said")), TEXT("Said"), None, TEXT("A"));
	Talk.Wire(None, TEXT("ReturnValue"), Once, TEXT("Condition"));
	Talk.Then(Talk.Event(TEXT("SimulatedTick")), Once);
	UEdGraphNode* Mark = Talk.Set(TEXT("Said"));
	Talk.Say(Mark, TEXT("Said"), TEXT("1"));
	Talk.Then(Once, Mark);
	UEdGraphNode* Poke = Talk.Add<UK2Node_MakeStruct>([](UK2Node_MakeStruct* Node) { Node->StructType = FPoke::StaticStruct(); });
	Talk.Say(Poke, TEXT("By"), TEXT("2"));
	Talk.Say(Poke, TEXT("Why"), TEXT("own"));
	UEdGraphNode* Bell = Talk.Add<UK2Node_MakeStruct>([](UK2Node_MakeStruct* Node) { Node->StructType = FBell::StaticStruct(); });
	Talk.Say(Bell, TEXT("Rung"), TEXT("5"));
	UEdGraphNode* Own = Talk.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSendTo"));
	Talk.Wire(Poke, TEXT("Poke"), Own, TEXT("Event"));
	Talk.Then(Mark, Own);
	UEdGraphNode* Everyone = Talk.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSend"));
	Talk.Wire(Bell, TEXT("Bell"), Everyone, TEXT("Event"));
	Talk.Then(Own, Everyone);

	auto Hear = [&Talk](UScriptStruct* Event, bool bLocal, bool bVerified)
	{
		return Talk.Add<UK2Node_MatchEvent>([=](UK2Node_MatchEvent* Node)
		{
			Node->Event = Event;
			Node->bLocal = bLocal;
			Node->bVerified = bVerified;
			Node->NodePosY = 100;
		});
	};
	// Name += By
	auto Grow = [&Talk](const TCHAR* Name, UEdGraphNode* From, const TCHAR* Pin)
	{
		UEdGraphNode* Sum = Talk.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Talk.Wire(Talk.Get(Name), Name, Sum, TEXT("A"));
		Talk.Wire(From, Pin, Sum, TEXT("B"));
		UEdGraphNode* Set = Talk.Set(Name);
		Talk.Wire(Sum, TEXT("ReturnValue"), Set, Name);
		return Set;
	};
	UEdGraphNode* InMatch = Hear(FPoke::StaticStruct(), false, false);
	UEdGraphNode* Parts = Talk.Add<UK2Node_BreakStruct>([](UK2Node_BreakStruct* Node) { Node->StructType = FPoke::StaticStruct(); });
	Talk.Wire(InMatch, TEXT("Event"), Parts, TEXT("Poke"));
	Talk.Then(InMatch, Grow(TEXT("Heard"), Parts, TEXT("By")));
	// Another that hears it, below the first: it runs after, and sees what that one did
	UEdGraphNode* Below = Hear(FPoke::StaticStruct(), false, false);
	Below->NodePosY = 500;
	UEdGraphNode* Copy = Talk.Set(TEXT("Below"));
	Talk.Wire(Talk.Get(TEXT("Heard")), TEXT("Heard"), Copy, TEXT("Below"));
	Talk.Then(Below, Copy);
	UEdGraphNode* Rings = Hear(FBell::StaticStruct(), false, false);
	GetDefault<S>()->SplitPin(Talk.Pin(Rings, TEXT("Event"), EGPD_Output));
	Talk.Then(Rings, Grow(TEXT("Rang"), Rings, TEXT("Event_Rung")));
	for (const bool bVerified : { false, true })
	{
		UEdGraphNode* Local = Hear(FPoke::StaticStruct(), true, bVerified);
		GetDefault<S>()->SplitPin(Talk.Pin(Local, TEXT("Event"), EGPD_Output));
		Talk.Then(Local, Grow(bVerified ? TEXT("Sure") : TEXT("Here"), Local, TEXT("Event_By")));
	}
	// Whether who joins was in the match before, in the match and on this machine
	UEdGraphNode* Joins = Talk.Event(TEXT("OnPlayerJoined"));
	UEdGraphNode* JoinsHere = Talk.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node)
	{
		Node->Hears = EMatchHeard::PlayerJoined;
		Node->bLocal = true;
	});
	for (UEdGraphNode* From : { Joins, JoinsHere })
	{
		const TCHAR* Name = From == Joins ? TEXT("Back") : TEXT("BackHere");
		UEdGraphNode* Set = Talk.Set(Name);
		Talk.Wire(From, TEXT("bRejoined"), Set, Name);
		Talk.Then(From, Set);
	}

	// Restart(To, Why, Numbers, Aim), a command
	UK2Node_CustomEvent* Restart = Talk.Add<UK2Node_CustomEvent>([](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = TEXT("Start Again"); });
	Restart->CreateUserDefinedPin(TEXT("To"), Int, EGPD_Output);
	Restart->CreateUserDefinedPin(TEXT("Why"), FDrawing::Type(S::PC_String), EGPD_Output);
	Restart->CreateUserDefinedPin(TEXT("Numbers"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array), EGPD_Output);
	Restart->CreateUserDefinedPin(TEXT("Aim"), FDrawing::Type(S::PC_Struct, FAim::StaticStruct()), EGPD_Output);
	GetDefault<S>()->SplitPin(Talk.Pin(Restart, TEXT("Aim"), EGPD_Output));
	Restart->CreateUserDefinedPin(TEXT("Volley"), FDrawing::Type(S::PC_Struct, FAim::StaticStruct(), EPinContainerType::Array), EGPD_Output);
	Check(UK2Node_MatchCommand::Takes(FDrawing::Type(S::PC_Struct, FAim::StaticStruct(), EPinContainerType::Array))
			&& !UK2Node_MatchCommand::Takes(FDrawing::Type(S::PC_String, nullptr, EPinContainerType::Array)),
		TEXT("Match Command takes an array of a C++ struct, and refuses one of text"));
	UK2Node_MatchCommand* Command = Talk.Add<UK2Node_MatchCommand>([](UK2Node_MatchCommand* Node) { Node->bWithOwnership = Node->bSecret = true; });
	Talk.Then(Restart, Command);
	UEdGraphNode* Last = Command;
	auto Keep = [&](const TCHAR* Name, UEdGraphNode* From, const TCHAR* Pin)
	{
		UEdGraphNode* Set = Talk.Set(Name);
		Talk.Wire(From, Pin, Set, Name);
		Talk.Then(Last, Set);
		Last = Set;
	};
	Keep(TEXT("Health"), Restart, TEXT("To"));
	Keep(TEXT("Reason"), Restart, TEXT("Why"));
	Keep(TEXT("By"), Command, TEXT("Sender"));
	UEdGraphNode* Length = Talk.Array(TEXT("Array_Length"));
	Talk.Wire(Restart, TEXT("Numbers"), Length, TEXT("TargetArray"));
	Keep(TEXT("Count"), Length, TEXT("ReturnValue"));
	Keep(TEXT("Aimed"), Restart, TEXT("Aim_Power"));
	UEdGraphNode* Volleys = Talk.Array(TEXT("Array_Length"));
	Talk.Wire(Restart, TEXT("Volley"), Volleys, TEXT("TargetArray"));
	Keep(TEXT("Volleys"), Volleys, TEXT("ReturnValue"));
	UEdGraphNode* Second = Talk.Array(TEXT("Array_Get"));
	Talk.Wire(Restart, TEXT("Volley"), Second, TEXT("TargetArray"));
	Talk.Say(Second, TEXT("Index"), TEXT("1"));
	GetDefault<S>()->SplitPin(Talk.Pin(Second, TEXT("Item"), EGPD_Output));
	Keep(TEXT("Volleyed"), Second, TEXT("Item_Power"));
	Talk.Compile();

	// Press, of Unreal's, calls it and the C++ class's own command
	UEdGraphNode* Press = Talk.Add<UK2Node_CustomEvent>([](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = TEXT("Press"); });
	UEdGraphNode* Array = Talk.Add<UK2Node_MakeArray>([](UK2Node_MakeArray*) {});
	UEdGraphNode* Asks = Talk.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(TEXT("Start Again")); });
	Talk.Say(Asks, TEXT("To"), TEXT("77"));
	Talk.Say(Asks, TEXT("Why"), TEXT("bored"));
	Talk.Say(Asks, TEXT("Aim"), TEXT("(At=(X=1,Y=2,Z=3),Power=4,bHard=True,Step=Last)"));
	UK2Node_MakeArray* Aims = Talk.Add<UK2Node_MakeArray>([](UK2Node_MakeArray*) {});
	Talk.Wire(Aims, TEXT("Array"), Asks, TEXT("Volley"));
	Aims->AddInputPin();
	Talk.Say(Aims, TEXT("[0]"), TEXT("(Power=5)"));
	Talk.Say(Aims, TEXT("[1]"), TEXT("(Power=6,bHard=True)"));
	Talk.Wire(Array, TEXT("Array"), Asks, TEXT("Numbers"));
	Talk.Say(Array, TEXT("[0]"), TEXT("6"));
	Talk.Then(Press, Asks);
	UEdGraphNode* Native = Talk.Call(ABase::StaticClass(), TEXT("Ask"));
	Talk.Wire(Array, TEXT("Array"), Native, TEXT("All"));
	Talk.Say(Native, TEXT("To"), TEXT("Second"));
	Talk.Then(Asks, Native);
	UClass* Class = Talk.Compile();

	AActor* A = World->SpawnActor<AActor>(Class, FVector::ZeroVector, FRotator::ZeroRotator);
	AActor* B = World->SpawnActor<AActor>(Class, FVector(9, 0, 0), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a Blueprint that hears, says and asks builds"));
	auto Frames = [Match](int32 Count)
	{
		for (int32 Frame = 0; Frame < Count; Frame++)
		{
			Match->Advance(1.0f / 60.0f);
		}
	};
	Frames(20);
	auto Is = [](const AActor* Actor, const TCHAR* Name) { return Read<int32>(Actor, Name); };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      heard %d below %d rang %d here %d sure %d"), Is(A, TEXT("Heard")), Is(A, TEXT("Below")), Is(A, TEXT("Rang")), Is(A, TEXT("Here")), Is(A, TEXT("Sure")));
	Check(Is(A, TEXT("Heard")) == 2 && Is(A, TEXT("Rang")) == 10 && Is(B, TEXT("Rang")) == 10, TEXT("Match Send To reaches one Actor, Match Send all, and a Match Event node hears them"));
	Check(Is(A, TEXT("Below")) == 2, TEXT("and one below it runs after it"));
	Check(Is(A, TEXT("Here")) == 2 && Is(A, TEXT("Sure")) == 2 && Is(B, TEXT("Sure")) == 2, TEXT("On Poke (Local) hears each once, and once more when it's Verified"));
	Check(!Read<bool>(A, TEXT("Back")) && !Read<bool>(A, TEXT("BackHere")), TEXT("On Player Joined says a new player wasn't in the match before, there and on this machine"));
	A->ProcessEvent(A->FindFunctionChecked(TEXT("Press")), nullptr);
	Check(Is(A, TEXT("Health")) == 0, TEXT("a command changes nothing where it's called"));
	Frames(20);
	Check(Is(A, TEXT("Asked")) == 601 && Is(A, TEXT("Health")) == 0, TEXT("a command With Ownership of an Actor that is nobody's is dropped"));
	Match->Stop();
	Command->bWithOwnership = false;
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("and without it"));
	Frames(20);
	A->ProcessEvent(A->FindFunctionChecked(TEXT("Press")), nullptr);
	Frames(20);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      health %d reason '%s' count %d by %d asked %d asker %d"), Is(A, TEXT("Health")), *Read<FString>(A, TEXT("Reason")), Is(A, TEXT("Count")),
		Read<FPlayerID>(A, TEXT("By")).Number, Is(A, TEXT("Asked")), Read<FPlayerID>(A, TEXT("Asker")).Number);
	Check(Is(A, TEXT("Health")) == 77 && Read<FString>(A, TEXT("Reason")) == TEXT("bored") && Is(A, TEXT("Count")) == 1, TEXT("the match runs it, with what it took"));
	Check(Is(A, TEXT("Aimed")) == 4, TEXT("a struct too, read by its split pin"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      volleys %d volleyed %d"), Is(A, TEXT("Volleys")), Is(A, TEXT("Volleyed")));
	Check(Is(A, TEXT("Volleys")) == 2 && Is(A, TEXT("Volleyed")) == 6, TEXT("and an array of structs"));
	Check(Read<FPlayerID>(A, TEXT("By")) != FPlayerID(), TEXT("knowing who sent it"));
	Check(Is(A, TEXT("Asked")) == 6 * 100 + 1 && Read<FPlayerID>(A, TEXT("Asker")) == Read<FPlayerID>(A, TEXT("By")), TEXT("a C++ command is sent from a Blueprint too"));
	Check(Is(B, TEXT("Health")) == 0 && Is(B, TEXT("Asked")) == 0, TEXT("to the Actor it was called on alone"));
	Match->Stop();

	// A command is asked from outside the match
	UEdGraphNode* Inside = Talk.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(TEXT("Start Again")); });
	Talk.Wire(Array, TEXT("Array"), Inside, TEXT("Numbers"));
	Talk.Then(Everyone, Inside);
	Talk.Compile();
	Check(!FPurrBuild::Build(World) && Inside->bHasCompilerMessage && Inside->ErrorMsg.Contains(TEXT("It's a command")), TEXT("a simulated graph that calls a command says so on the node"));
	Inside->BreakAllNodeLinks();
	UEdGraphNode* Empty = Talk.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSend"));
	Talk.Then(Everyone, Empty);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Talk.Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Talk.Blueprint, EBlueprintCompileOptions::SkipGarbageCollection);
	Check(!FPurrBuild::Build(World), TEXT("and Match Send of nothing stops the build"));
	Empty->DestroyNode();
	Restart->CreateUserDefinedPin(TEXT("Words"), FDrawing::Type(S::PC_String, nullptr, EPinContainerType::Array), EGPD_Output);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Talk.Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Talk.Blueprint, EBlueprintCompileOptions::SkipGarbageCollection);
	Check(Talk.Blueprint->Status == BS_Error && Restart->ErrorMsg.Contains(TEXT("A command can't take 'Words'")), TEXT("and what a command can't take is said on its event"));
	for (TActorIterator<ABase> Actor(World, TSubclassOf<ABase>(Talk.Blueprint->GeneratedClass)); Actor; ++Actor) // Compiling made them anew
	{
		Actor->Destroy();
	}
}

// A Custom Event with a Match View Call node: a simulated graph's call plays it here, by what the class of the Actor has
static void CheckViewCalls(UPurrMatch* Match, UWorld* World)
{
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int), Text = FDrawing::Type(S::PC_String), Point = FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get());
	FDrawing Drum(TEXT("BP_Drum"), ASimulatedActor::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Drum.Blueprint, TEXT("Beats"), Int);
	const TPair<const TCHAR*, FEdGraphPinType> Variables[] = { { TEXT("Heard"), Int }, { TEXT("Sum"), Int }, { TEXT("Word"), Text }, { TEXT("Where"), Point }, { TEXT("Sure"), Int }, { TEXT("Mine"), Int } };
	for (const TPair<const TCHAR*, FEdGraphPinType>& One : Variables)
	{
		FBlueprintEditorUtils::AddMemberVariable(Drum.Blueprint, One.Key, One.Value);
		Drum.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Drum.Blueprint, One.Key)].PropertyFlags |= CPF_Transient;
	}
	Drum.Compile();
	const auto Named = [&](const TCHAR* Name) { return Drum.Add<UK2Node_CustomEvent>([Name](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = Name; }); };
	const auto Set = [&](UEdGraphNode* After, const TCHAR* Name, UEdGraphNode* From, const TCHAR* Out)
	{
		UEdGraphNode* Is = Drum.Set(Name);
		Drum.Wire(From, Out, Is, Name);
		Drum.Then(After, Is);
		return Is;
	};
	const auto Count = [&](UEdGraphNode* After, const TCHAR* Name, UEdGraphNode* By = nullptr)
	{
		UEdGraphNode* More = Drum.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Drum.Wire(Drum.Get(Name), Name, More, TEXT("A"));
		By ? Drum.Wire(By, TEXT("Amount"), More, TEXT("B")) : Drum.Say(More, TEXT("B"), TEXT("1"));
		return Set(After, Name, More, TEXT("ReturnValue"));
	};
	UK2Node_CustomEvent* Hit = Named(TEXT("Play Hit"));
	Hit->CreateUserDefinedPin(TEXT("Amount"), Int, EGPD_Output);
	Hit->CreateUserDefinedPin(TEXT("Said"), Text, EGPD_Output);
	Hit->CreateUserDefinedPin(TEXT("At"), Point, EGPD_Output);
	UEdGraphNode* Shows = Drum.Add<UK2Node_MatchViewCall>([](UK2Node_MatchViewCall*) {});
	Drum.Then(Hit, Shows);
	UEdGraphNode* Last = Set(Set(Count(Count(Shows, TEXT("Heard")), TEXT("Sum"), Hit), TEXT("Word"), Hit, TEXT("Said")), TEXT("Where"), Hit, TEXT("At"));
	UEdGraphNode* Hide = Drum.Call(AActor::StaticClass(), TEXT("SetActorHiddenInGame")); // Unreal's alone, which a simulated graph can't
	Drum.Say(Hide, TEXT("bNewHidden"), TEXT("true"));
	Drum.Then(Last, Hide);
	UEdGraphNode* Death = Named(TEXT("PlayDeath"));
	UEdGraphNode* Waits = Drum.Add<UK2Node_MatchViewCall>([](UK2Node_MatchViewCall* Node) { Node->bVerified = true; });
	Drum.Then(Death, Waits);
	Count(Waits, TEXT("Sure"));
	Drum.Compile();
	const auto Plays = [&](const TCHAR* Name) { return Drum.Add<UK2Node_CallFunction>([Name](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(Name); }); };
	UEdGraphNode* First = Drum.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	UEdGraphNode* None = Drum.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
	Drum.Wire(Drum.Get(TEXT("Beats")), TEXT("Beats"), None, TEXT("A"));
	Drum.Wire(None, TEXT("ReturnValue"), First, TEXT("Condition"));
	Drum.Then(Drum.Event(TEXT("SimulatedTick")), First);
	UEdGraphNode* Loud = Plays(TEXT("Play Hit"));
	Drum.Say(Loud, TEXT("Amount"), TEXT("7"));
	Drum.Say(Loud, TEXT("Said"), TEXT("dum"));
	Drum.Say(Loud, TEXT("At"), TEXT("1, 2, 3"));
	Drum.Then(First, Loud);
	UEdGraphNode* Dies = Plays(TEXT("PlayDeath"));
	Drum.Then(Loud, Dies);
	Count(Dies, TEXT("Beats"));
	UEdGraphNode* Press = Named(TEXT("Press")); // This machine's own, which plays it at once
	UEdGraphNode* Own = Plays(TEXT("Play Hit"));
	Drum.Say(Own, TEXT("Amount"), TEXT("100"));
	Drum.Then(Press, Own);
	UClass* Drums = Drum.Compile();
	FDrawing Snare(TEXT("BP_Snare"), Drums); // Overrides one
	Snare.Compile();
	int32 Y = 0;
	UEdGraphNode* Over = FKismetEditorUtilities::AddDefaultEventNode(Snare.Blueprint, Snare.Graph, TEXT("Play Hit"), Drums, Y);
	UEdGraphNode* Mine = Snare.Set(TEXT("Mine"));
	Snare.Wire(Over, TEXT("Amount"), Mine, TEXT("Mine"));
	Snare.Then(Over, Mine);
	AActor* A = World->SpawnActor<AActor>(Drums);
	AActor* B = World->SpawnActor<AActor>(Snare.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a Blueprint with view calls of its own builds"));
	for (int32 Frame = 0; Frame < 20; Frame++) Match->Advance(1 / 60.0f);
	const auto Is = [](const AActor* Actor, const TCHAR* Name) { return Read<int32>(Actor, Name); };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      heard %d sum %d '%s' at %s sure %d, and %d %d"), Is(A, TEXT("Heard")), Is(A, TEXT("Sum")), *Read<FString>(A, TEXT("Word")), *Read<FVector>(A, TEXT("Where")).ToString(),
		Is(A, TEXT("Sure")), Is(B, TEXT("Heard")), Is(B, TEXT("Mine")));
	Check(Is(A, TEXT("Heard")) == 1 && Is(A, TEXT("Sum")) == 7 && Read<FString>(A, TEXT("Word")) == TEXT("dum") && Read<FVector>(A, TEXT("Where")).Equals(FVector(1, 2, 3)) && A->IsHidden(),
		TEXT("a simulated graph's call plays the Custom Event once on this machine, with what it was handed"));
	Check(Is(A, TEXT("Sure")) == 1 && Is(B, TEXT("Sure")) == 1, TEXT("and a Verified one once it's confirmed"));
	Check(Is(B, TEXT("Heard")) == 0 && Is(B, TEXT("Mine")) == 7, TEXT("a Blueprint under it plays its own"));
	A->ProcessEvent(A->FindFunctionChecked(TEXT("Press")), nullptr);
	Check(Is(A, TEXT("Heard")) == 2 && Is(A, TEXT("Sum")) == 107, TEXT("called from this machine's own graph it plays at once"));
	Match->Stop();
	A->Destroy();
	B->Destroy();
	Hit->CreateUserDefinedPin(TEXT("All"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array), EGPD_Output);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Drum.Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Drum.Blueprint, EBlueprintCompileOptions::SkipGarbageCollection);
	Check(Drum.Blueprint->Status == BS_Error && Hit->ErrorMsg.Contains(TEXT("A view call can't take 'All'")), TEXT("what it can't take is said on the event"));
}

// On Hit Points Changed, in the match and on this machine
static void CheckChanges(UPurrMatch* Match, UWorld* World)
{
	FDrawing Forge(TEXT("BP_Forge"), ABase::StaticClass());
	for (const TCHAR* Name : { TEXT("Hit Points"), TEXT("Gained"), TEXT("Twice"), TEXT("Here"), TEXT("Sure") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Forge.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	for (const TCHAR* Name : { TEXT("Here"), TEXT("Sure") })
	{
		Forge.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Forge.Blueprint, Name)].PropertyFlags |= CPF_Transient;
	}
	Forge.Compile();
	auto Hear = [&Forge](bool bLocal, bool bVerified, int32 Y)
	{
		return Forge.Add<UK2Node_MatchEvent>([=](UK2Node_MatchEvent* Node)
		{
			Node->Hears = EMatchHeard::Changed;
			Node->Field.SetSelfMember(TEXT("Hit Points"));
			Node->bLocal = bLocal;
			Node->bVerified = bVerified;
			Node->NodePosY = Y;
		});
	};
	// Name += A Of B
	auto Grow = [&Forge](const TCHAR* Name, FName Of, UEdGraphNode* A, const TCHAR* OutA, UEdGraphNode* B, const TCHAR* OutB)
	{
		UEdGraphNode* One = Forge.Call(UKismetMathLibrary::StaticClass(), Of);
		Forge.Wire(A, OutA, One, TEXT("A"));
		Forge.Wire(B, OutB, One, TEXT("B"));
		UEdGraphNode* Sum = Forge.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Forge.Wire(Forge.Get(Name), Name, Sum, TEXT("A"));
		Forge.Wire(One, TEXT("ReturnValue"), Sum, TEXT("B"));
		UEdGraphNode* Set = Forge.Set(Name);
		Forge.Wire(Sum, TEXT("ReturnValue"), Set, Name);
		return Set;
	};
	// Each tick: 3 more, up to 30
	UEdGraphNode* Less = Forge.Call(UKismetMathLibrary::StaticClass(), TEXT("Less_IntInt"));
	Forge.Wire(Forge.Get(TEXT("Hit Points")), TEXT("Hit Points"), Less, TEXT("A"));
	Forge.Say(Less, TEXT("B"), TEXT("30"));
	UEdGraphNode* If = Forge.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	Forge.Wire(Less, TEXT("ReturnValue"), If, TEXT("Condition"));
	Forge.Then(Forge.Event(TEXT("SimulatedTick")), If);
	UEdGraphNode* More = Forge.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Forge.Wire(Forge.Get(TEXT("Hit Points")), TEXT("Hit Points"), More, TEXT("A"));
	Forge.Say(More, TEXT("B"), TEXT("3"));
	UEdGraphNode* Set = Forge.Set(TEXT("Hit Points"));
	Forge.Wire(More, TEXT("ReturnValue"), Set, TEXT("Hit Points"));
	Forge.Then(If, Set);
	// In the match, one after the other: what it gained, and then twice that
	UEdGraphNode* First = Hear(false, false, 100);
	Forge.Then(First, Grow(TEXT("Gained"), TEXT("Subtract_IntInt"), First, TEXT("Now"), First, TEXT("Was")));
	UEdGraphNode* Second = Hear(false, false, 500);
	UEdGraphNode* Gained = Forge.Get(TEXT("Gained"));
	UEdGraphNode* Double = Forge.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Forge.Wire(Gained, TEXT("Gained"), Double, TEXT("A"));
	Forge.Wire(Gained, TEXT("Gained"), Double, TEXT("B"));
	UEdGraphNode* Twice = Forge.Set(TEXT("Twice"));
	Forge.Wire(Double, TEXT("ReturnValue"), Twice, TEXT("Twice"));
	Forge.Then(Second, Twice);
	for (const bool bVerified : { false, true })
	{
		UEdGraphNode* Local = Hear(true, bVerified, 900);
		Forge.Then(Local, Grow(bVerified ? TEXT("Sure") : TEXT("Here"), TEXT("Subtract_IntInt"), Local, TEXT("Now"), Local, TEXT("Was")));
	}
	UClass* Class = Forge.Compile();
	AActor* A = World->SpawnActor<AActor>(Class, FVector::ZeroVector, FRotator::ZeroRotator);
	auto Play = [&](const TCHAR* What)
	{
		Check(FPurrBuild::Build(World) && Match->Start(FString()), What);
		for (int32 Frame = 0; Frame < 30; Frame++)
		{
			Match->Advance(1.0f / 60.0f);
		}
		Match->Stop();
	};
	Play(TEXT("a Blueprint that hears its own variable change builds"));
	auto Is = [&A](const TCHAR* Name) { return Read<int32>(A, Name); };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      points %d gained %d twice %d here %d sure %d"), Is(TEXT("Hit Points")), Is(TEXT("Gained")), Is(TEXT("Twice")), Is(TEXT("Here")), Is(TEXT("Sure")));
	Check(Is(TEXT("Hit Points")) == 30 && Is(TEXT("Gained")) == 30 && Is(TEXT("Twice")) == 60, TEXT("the match hears each change, the topmost node first"));
	Check(Is(TEXT("Here")) == 30 && Is(TEXT("Sure")) == 30, TEXT("and this machine hears each, as predicted and once it's confirmed"));

	FBlueprintEditorUtils::RenameMemberVariable(Forge.Blueprint, TEXT("Hit Points"), TEXT("Health"));
	Forge.Compile();
	Check(CastChecked<UK2Node_MatchEvent>(First)->Field.GetMemberName() == TEXT("Health") && FPurrBuild::Build(World), TEXT("its events follow a variable's new name"));
	A->Destroy();
}

// The match's clock, slowed by a graph
static void CheckClock(UPurrMatch* Match, UWorld* World)
{
	FDrawing Clock(TEXT("BP_Clock"), ABase::StaticClass());
	const TPair<const TCHAR*, const TCHAR*> Reads[] = { { TEXT("Scale"), TEXT("MatchTimeScale") }, { TEXT("Now"), TEXT("MatchTime") }, { TEXT("Raw"), TEXT("MatchUnscaledTime") },
		{ TEXT("Step"), TEXT("MatchDeltaTime") }, { TEXT("RawStep"), TEXT("MatchUnscaledDeltaTime") }, { TEXT("Fixed"), TEXT("MatchFixedDeltaTime") }, { TEXT("FixedNow"), TEXT("MatchFixedTime") } };
	for (const auto& [Name, Node] : Reads)
	{
		FBlueprintEditorUtils::AddMemberVariable(Clock.Blueprint, Name, FDrawing::Type(S::PC_Real));
	}
	Clock.Compile();
	UEdGraphNode* Slow = Clock.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSetTimeScale"));
	Clock.Say(Slow, TEXT("Scale"), TEXT("0.25"));
	Clock.Then(Clock.Event(TEXT("OnSpawned")), Slow);
	UEdGraphNode* Last = Clock.Event(TEXT("SimulatedTick"));
	for (const auto& [Name, Node] : Reads)
	{
		UEdGraphNode* Set = Clock.Set(Name);
		Clock.Wire(Clock.Call(UPurrMatchNodes::StaticClass(), Node), TEXT("ReturnValue"), Set, Name);
		Clock.Then(Last, Set);
		Last = Set;
	}
	int32 Y = 0; // Unreal's own event, beside the match's
	Clock.Then(FKismetEditorUtilities::AddDefaultEventNode(Clock.Blueprint, Clock.Graph, TEXT("ReceiveTick"), AActor::StaticClass(), Y), Clock.Call(UKismetSystemLibrary::StaticClass(), TEXT("PrintString")));
	AActor* A = World->SpawnActor<AActor>(Clock.Compile(), FVector::ZeroVector, FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a Blueprint that slows the match's clock builds"));
	for (int32 Frame = 0; Frame < 41; Frame++)
	{
		Match->Advance(1.0f / 60.0f);
	}
	auto Is = [A](const TCHAR* Name) { return Read<double>(A, Name); };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      scale %.2f, %.3f s of %.3f, steps %.5f of %.5f, the physics' %.5f to %.3f"), Is(TEXT("Scale")), Is(TEXT("Now")), Is(TEXT("Raw")), Is(TEXT("Step")),
		Is(TEXT("RawStep")), Is(TEXT("Fixed")), Is(TEXT("FixedNow")));
	const auto Near = [](double X, double Y) { return FMath::IsNearlyEqual(X, Y, 1e-3); };
	Check(Near(Is(TEXT("Scale")), 0.25) && Near(Is(TEXT("Step")), 0.25 / 60) && Near(Is(TEXT("RawStep")), 1.0 / 60) && Near(Is(TEXT("Fixed")), 1.0 / 60)
		&& Is(TEXT("Raw")) > 0.6 && Is(TEXT("Now")) < 0.3 * Is(TEXT("Raw")) && Is(TEXT("FixedNow")) <= Is(TEXT("Now")) + 1e-3, TEXT("the match's time goes at a quarter, and what's unscaled as it did"));
	A->DispatchBeginPlay(); // Which no game mode does here, and till then nothing ticks
	Check(A->IsActorTickEnabled(), TEXT("and its Event Tick is called each frame"));
	Match->Stop();
	A->Destroy();
}

// The player's input: Set Input in an event of Unreal's, and the Simulated Tick that has it
static void CheckInput(UPurrMatch* Match, UWorld* World)
{
	FDrawing Aims(TEXT("BP_Aims"), AAimer::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Aims.Blueprint, TEXT("Turned"), FDrawing::Type(S::PC_Real));
	Aims.Compile();
	UEdGraphNode* Tick = Aims.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node)
	{
		Node->Hears = EMatchHeard::Input;
		Node->Event = FAimInput::StaticStruct();
		Node->bWithOwner = true;
	});
	GetDefault<S>()->SplitPin(Aims.Pin(Tick, TEXT("Input"), EGPD_Output));
	UEdGraphNode* Keep = Aims.Set(TEXT("Turned"));
	Aims.Wire(Tick, TEXT("Input_Yaw"), Keep, TEXT("Turned"));
	Aims.Then(Tick, Keep);
	UEdGraphNode* Press = Aims.Add<UK2Node_CustomEvent>([](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = TEXT("Press"); });
	UEdGraphNode* Made = Aims.Add<UK2Node_MakeStruct>([](UK2Node_MakeStruct* Node) { Node->StructType = FAimInput::StaticStruct(); });
	Aims.Say(Made, TEXT("Yaw"), TEXT("3"));
	UEdGraphNode* Give = Aims.Call(UPurrInputNodes::StaticClass(), TEXT("SetInput"));
	Aims.Wire(Made, TEXT("AimInput"), Give, TEXT("Input"));
	Aims.Then(Press, Give);
	UClass* Class = Aims.Compile();

	AActor* A = World->SpawnActor<AActor>(Class, FVector::ZeroVector, FRotator::ZeroRotator);
	CastChecked<AAimer>(A)->JumpAction = TestAction(TEXT("IA_Jump"), EInputActionValueType::Boolean); // One left empty is a warning
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a Blueprint that sets the player's input builds"));
	auto Frames = [Match](int32 Count)
	{
		for (int32 Frame = 0; Frame < Count; Frame++)
		{
			Match->Advance(1.0f / 60.0f);
		}
	};
	Frames(10);
	Check(Read<double>(A, TEXT("Turned")) == 0, TEXT("one that isn't set is its struct's defaults"));
	A->ProcessEvent(A->FindFunctionChecked(TEXT("Press")), nullptr);
	Frames(10);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      turned %f"), Read<double>(A, TEXT("Turned")));
	Check(Read<double>(A, TEXT("Turned")) == 3, TEXT("Set Input reaches the Simulated Tick that has it"));
	Match->Stop();

	UEdGraphNode* Inside = Aims.Call(UPurrInputNodes::StaticClass(), TEXT("SetInput"));
	Aims.Wire(Made, TEXT("AimInput"), Inside, TEXT("Input"));
	Aims.Then(Keep, Inside);
	Aims.Compile();
	Check(!FPurrBuild::Build(World) && Inside->bHasCompilerMessage && Inside->ErrorMsg.Contains(TEXT("put Set Input in Event Tick")), TEXT("a simulated graph that sets it says where it goes"));
	for (TActorIterator<AAimer> Actor(World, TSubclassOf<AAimer>(Aims.Blueprint->GeneratedClass)); Actor; ++Actor) // Compiling made them anew
	{
		Actor->Destroy();
	}
}

UInputAction* TestAction(const TCHAR* Name, EInputActionValueType Type)
{
	UPackage* In = CreatePackage(*(FString(TEXT("/Game/Input/")) + Name));
	UInputAction* Action = FindObject<UInputAction>(In, Name);
	if (!Action)
	{
		Action = NewObject<UInputAction>(In, Name, RF_Public | RF_Standalone | RF_MarkAsRootSet);
		Action->ValueType = Type;
	}
	return Action;
}

// Delay, as event graphs have it: what's wired to it goes on later, and what isn't goes on at once
static void CheckDelays(UPurrMatch* Match, UWorld* World)
{
	FDrawing Later(TEXT("BP_Later"), ABase::StaticClass());
	for (const TCHAR* Name : { TEXT("Late"), TEXT("Soon"), TEXT("Told"), TEXT("Loops"), TEXT("Ticks"), TEXT("Passed"), TEXT("Arm"), TEXT("Met"), TEXT("Sum"), TEXT("Never"), TEXT("Heard") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Later.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	FBlueprintEditorUtils::AddMemberVariable(Later.Blueprint, TEXT("Shown"), FDrawing::Type(S::PC_Object, ABase::StaticClass()));
	Later.Compile();
	auto Wait = [&Later](const TCHAR* Seconds, const TCHAR* Name = TEXT("Delay"))
	{
		UEdGraphNode* Node = Later.Call(UKismetSystemLibrary::StaticClass(), Name);
		if (Seconds)
		{
			Later.Say(Node, TEXT("Duration"), Seconds);
		}
		return Node;
	};
	auto Set = [&Later](const TCHAR* Name, UEdGraphNode* From, const TCHAR* Pin)
	{
		UEdGraphNode* Node = Later.Set(Name);
		Later.Wire(From, Pin, Node, Name);
		return Node;
	};
	auto Grow = [&](const TCHAR* Name, UEdGraphNode* From = nullptr, const TCHAR* Pin = nullptr) // Name = Name + From, or 1
	{
		UEdGraphNode* Plus = Later.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Later.Wire(Later.Get(Name), Name, Plus, TEXT("A"));
		From ? Later.Wire(From, Pin, Plus, TEXT("B")) : Later.Say(Plus, TEXT("B"), TEXT("1"));
		return Set(Name, Plus, TEXT("ReturnValue"));
	};
	UEdGraphNode* Tick = Later.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchTick"));

	UEdGraphNode* Steps = Later.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
	for (int32 i = 0; i < 4; i++)
	{
		CastChecked<UK2Node_ExecutionSequence>(Steps)->AddInputPin();
	}
	Later.Then(Later.Event(TEXT("OnSpawned")), Steps);
	// One arm waits a tenth of a second and then a twentieth, and the next doesn't wait for it
	UEdGraphNode* Tenth = Wait(TEXT("0.1"));
	UEdGraphNode* Twentieth = Wait(TEXT("0.05"));
	Later.Then(Steps, Tenth, TEXT("then_0"));
	Later.Then(Tenth, Twentieth);
	Later.Then(Twentieth, Set(TEXT("Late"), Tick, TEXT("ReturnValue")));
	UEdGraphNode* Soon = Later.Set(TEXT("Soon"));
	Later.Say(Soon, TEXT("Soon"), TEXT("1"));
	Later.Then(Steps, Soon, TEXT("then_1"));
	// Round and round, by a wire back
	UEdGraphNode* Loops = Grow(TEXT("Loops"));
	UEdGraphNode* Next = Wait(nullptr, TEXT("DelayUntilNextTick"));
	Later.Then(Steps, Loops, TEXT("then_2"));
	Later.Then(Loops, Next);
	Later.Then(Next, Loops);
	// One side of a Branch waits before what both lead to, with what a Cast gave before
	UEdGraphNode* If = Later.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	UEdGraphNode* First = Later.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
	UEdGraphNode* Casts = Later.Add<UK2Node_DynamicCast>([](UK2Node_DynamicCast* Node) { Node->TargetType = ABase::StaticClass(); });
	FBlueprintEditorUtils::AddMemberVariable(Later.Blueprint, TEXT("Any"), FDrawing::Type(S::PC_Object, ASimulatedActor::StaticClass()));
	Later.Compile();
	UEdGraphNode* Any = Later.Set(TEXT("Any"));
	Later.Wire(Later.Add<UK2Node_Self>([](UK2Node_Self*) {}), TEXT("self"), Any, TEXT("Any"));
	Later.Wire(Later.Get(TEXT("Any")), TEXT("Any"), Casts, TEXT("Object"));
	Later.Wire(Later.Get(TEXT("Arm")), TEXT("Arm"), First, TEXT("A"));
	Later.Wire(First, TEXT("ReturnValue"), If, TEXT("Condition"));
	Later.Then(Steps, Any, TEXT("then_3"));
	Later.Then(Any, Casts);
	Later.Then(Casts, If);
	UEdGraphNode* Arm = Later.Set(TEXT("Arm"));
	Later.Say(Arm, TEXT("Arm"), TEXT("1"));
	UEdGraphNode* Short = Wait(TEXT("0.05"));
	UEdGraphNode* Met = Grow(TEXT("Met"));
	Later.Then(If, Short);
	Later.Then(Short, Arm);
	Later.Then(Arm, Met);
	Later.Then(If, Met, TEXT("else"));
	Later.Then(Met, Set(TEXT("Shown"), Casts, TEXT("AsBase")));
	// In a loop's body the first turn waits, and the others find it waiting
	UEdGraphNode* Over = Later.Macro(TEXT("ForLoop"));
	Later.Say(Over, TEXT("FirstIndex"), TEXT("3"));
	Later.Say(Over, TEXT("LastIndex"), TEXT("5"));
	Later.Then(Steps, Over, TEXT("then_4"));
	UEdGraphNode* Body = Wait(TEXT("0.05"));
	Later.Then(Over, Body, TEXT("LoopBody"));
	Later.Then(Body, Grow(TEXT("Sum"), Over, TEXT("Index")));
	// A custom event's own value, after a wait it's told
	UK2Node_CustomEvent* Tells = Later.Add<UK2Node_CustomEvent>([](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = TEXT("Tell Later"); });
	Tells->CreateUserDefinedPin(TEXT("How Many"), FDrawing::Type(S::PC_Int), EGPD_Output);
	Tells->CreateUserDefinedPin(TEXT("After"), FDrawing::Type(S::PC_Real), EGPD_Output);
	UEdGraphNode* Told = Wait(nullptr);
	Later.Wire(Tells, TEXT("After"), Told, TEXT("Duration"));
	Later.Then(Tells, Told);
	Later.Then(Told, Set(TEXT("Told"), Tells, TEXT("How Many")));
	Later.Compile();
	UEdGraphNode* Tell = Later.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(TEXT("Tell Later")); });
	Later.Say(Tell, TEXT("How Many"), TEXT("7"));
	Later.Say(Tell, TEXT("After"), TEXT("0.05"));
	Later.Then(Steps, Tell, TEXT("then_5"));
	// Every tick: a Delay lets one through each tenth of a second, and a Retriggerable one never, as each sets it back
	UEdGraphNode* Ticks = Grow(TEXT("Ticks"));
	UEdGraphNode* Again = Wait(TEXT("0.1"), TEXT("RetriggerableDelay"));
	UEdGraphNode* Never = Later.Set(TEXT("Never"));
	Later.Say(Never, TEXT("Never"), TEXT("1"));
	UEdGraphNode* Every = Later.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
	Later.Then(Later.Event(TEXT("SimulatedTick")), Ticks);
	Later.Then(Ticks, Every);
	Later.Then(Every, Again, TEXT("then_0"));
	Later.Then(Again, Never);
	UEdGraphNode* Each = Wait(TEXT("0.1"));
	Later.Then(Every, Each, TEXT("then_1"));
	Later.Then(Each, Grow(TEXT("Passed")));
	// What an event holds, after one
	UEdGraphNode* Hears = Later.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node) { Node->Event = FPoke::StaticStruct(); });
	GetDefault<S>()->SplitPin(Later.Pin(Hears, TEXT("Event"), EGPD_Output));
	UEdGraphNode* Poked = Wait(TEXT("0.05"));
	Later.Then(Hears, Poked);
	Later.Then(Poked, Grow(TEXT("Heard"), Hears, TEXT("Event_By")));
	UEdGraphNode* Poke = Later.Add<UK2Node_MakeStruct>([](UK2Node_MakeStruct* Node) { Node->StructType = FPoke::StaticStruct(); });
	Later.Say(Poke, TEXT("By"), TEXT("4"));
	UEdGraphNode* Send = Later.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSendTo"));
	Later.Wire(Poke, TEXT("Poke"), Send, TEXT("Event"));
	Later.Then(Soon, Send);

	AActor* Actor = World->SpawnActor<AActor>(Later.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph with Delays builds"));
	auto Frames = [Match](int32 Count)
	{
		for (int32 Frame = 0; Frame < Count; Frame++)
		{
			Match->Advance(1.0f / 60.0f);
		}
	};
	auto Is = [Actor](const TCHAR* Name) { return Read<int32>(Actor, Name); };
	Frames(2);
	Check(Is(TEXT("Soon")) == 1 && Is(TEXT("Late")) == 0 && Is(TEXT("Met")) == 0 && Is(TEXT("Told")) == 0, TEXT("a Sequence goes on past a Delay, and what's after one waits"));
	Frames(30);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      late %d loops %d ticks %d passed %d arm %d met %d sum %d never %d told %d heard %d"), Is(TEXT("Late")), Is(TEXT("Loops")), Is(TEXT("Ticks")), Is(TEXT("Passed")),
		Is(TEXT("Arm")), Is(TEXT("Met")), Is(TEXT("Sum")), Is(TEXT("Never")), Is(TEXT("Told")), Is(TEXT("Heard")));
	Check(Is(TEXT("Late")) == 9, TEXT("two Delays in a row wait for both"));
	Check(Is(TEXT("Arm")) == 1 && Is(TEXT("Met")) == 1 && Read<TObjectPtr<AActor>>(Actor, TEXT("Shown")) == Actor, TEXT("one side of a Branch waits before what both lead to, with what a Cast gave"));
	Check(Is(TEXT("Loops")) > 25 && Is(TEXT("Loops")) >= Is(TEXT("Ticks")), TEXT("a wire back goes round once a tick"));
	Check(Is(TEXT("Sum")) == 3, TEXT("in a loop's body the first turn's goes on"));
	Check(Is(TEXT("Told")) == 7 && Is(TEXT("Heard")) == 4, TEXT("with what a custom event and the match's were given"));
	Check(Is(TEXT("Passed")) == Is(TEXT("Ticks")) / 7 && Is(TEXT("Never")) == 0, TEXT("a Delay each tick lets one through, and a Retriggerable Delay starts over"));
	Match->Stop();
	Actor->Destroy();
}

// A State Machine node: each state's pins in order, a restart, Ticks In State, and a machine that isn't there
static void CheckMachines(UPurrMatch* Match, UWorld* World)
{
	FDrawing Guard(TEXT("BP_Guard"), ASimulatedActor::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Guard.Blueprint, TEXT("Step"), FDrawing::Type(S::PC_Byte, StaticEnum<EStep>()), TEXT("First"));
	for (const TCHAR* Name : { TEXT("Firsts"), TEXT("Left"), TEXT("Entered"), TEXT("Seconds"), TEXT("InIt") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Guard.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	Guard.Compile();
	auto Grow = [&Guard](const TCHAR* Name)
	{
		UEdGraphNode* Plus = Guard.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Guard.Wire(Guard.Get(Name), Name, Plus, TEXT("A"));
		Guard.Say(Plus, TEXT("B"), TEXT("1"));
		UEdGraphNode* Set = Guard.Set(Name);
		Guard.Wire(Plus, TEXT("ReturnValue"), Set, Name);
		return Set;
	};
	UK2Node_StateMachine* Machine = Guard.Add<UK2Node_StateMachine>([](UK2Node_StateMachine* Node)
	{
		Node->Enum = StaticEnum<EStep>();
		Node->bEnters = Node->bExits = true;
	});
	Guard.Then(Guard.Event(TEXT("SimulatedTick")), Machine);
	Guard.Wire(Guard.Get(TEXT("Step")), TEXT("Step"), Machine, TEXT("State"));
	// First: one tick, then Second
	UEdGraphNode* Firsts = Grow(TEXT("Firsts"));
	UEdGraphNode* ToSecond = Guard.Set(TEXT("Step"));
	Guard.Say(ToSecond, TEXT("Step"), TEXT("Second"));
	Guard.Then(Machine, Firsts, TEXT("Simulate_First"));
	Guard.Then(Firsts, ToSecond);
	Guard.Then(Machine, Grow(TEXT("Left")), TEXT("Exit_First"));
	Guard.Then(Machine, Grow(TEXT("Entered")), TEXT("Enter_Second"));
	// Second: how long it's been in it, and a restart in its third tick
	UEdGraphNode* Seconds = Grow(TEXT("Seconds"));
	UEdGraphNode* InIt = Guard.Set(TEXT("InIt"));
	Guard.Wire(Guard.Call(UPurrMatchNodes::StaticClass(), TEXT("TicksInState")), TEXT("ReturnValue"), InIt, TEXT("InIt"));
	UEdGraphNode* Third = Guard.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
	Guard.Wire(Guard.Get(TEXT("Seconds")), TEXT("Seconds"), Third, TEXT("A"));
	Guard.Say(Third, TEXT("B"), TEXT("3"));
	UEdGraphNode* If = Guard.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	Guard.Wire(Third, TEXT("ReturnValue"), If, TEXT("Condition"));
	UEdGraphNode* Restart = Guard.Call(UPurrMatchNodes::StaticClass(), TEXT("RestartStateMachine"));
	Guard.Then(Machine, Seconds, TEXT("Simulate_Second"));
	Guard.Then(Seconds, InIt);
	Guard.Then(InIt, If);
	Guard.Then(If, Restart);

	AActor* Actor = World->SpawnActor<AActor>(Guard.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a Blueprint with a State Machine node builds"));
	for (int32 Frame = 0; Frame < 20; Frame++)
	{
		Match->Advance(1.0f / 60.0f);
	}
	auto Is = [Actor](const TCHAR* Name) { return Read<int32>(Actor, Name); };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      firsts %d left %d entered %d seconds %d in it %d"), Is(TEXT("Firsts")), Is(TEXT("Left")), Is(TEXT("Entered")), Is(TEXT("Seconds")), Is(TEXT("InIt")));
	Check(Is(TEXT("Firsts")) == 1 && Is(TEXT("Left")) == 1 && Read<EStep>(Actor, TEXT("Step")) == EStep::Second, TEXT("a state's pin runs while the machine is in it, and its Exit when it's left"));
	Check(Is(TEXT("Seconds")) > 4 && Is(TEXT("Entered")) == 2, TEXT("Enter runs when it's entered, and again after Restart State Machine"));
	Check(Is(TEXT("InIt")) == Is(TEXT("Seconds")) - 4, TEXT("Ticks In State counts from 0 in the tick it was entered, again after a restart"));
	Match->Stop();

	Guard.Say(Restart, TEXT("Machine"), TEXT("Nope"));
	Guard.Compile();
	Check(!FPurrBuild::Build(World) && Restart->bHasCompilerMessage && Restart->ErrorMsg.Contains(TEXT("no State Machine node named Nope")), TEXT("a machine that isn't there is said on the node that names it"));
	Guard.Say(Restart, TEXT("Machine"), TEXT("None"));

	// A state's pin that comes back to its own node would run the state in itself without end
	UEdGraphNode* Again = Guard.Set(TEXT("InIt"));
	Guard.Then(If, Again, TEXT("else"));
	Guard.Then(Again, Machine);
	Guard.Compile();
	Check(!FPurrBuild::Build(World) && Machine->ErrorMsg.Contains(TEXT("comes back to its own State Machine node")), TEXT("a state's pin that comes back to its own node is refused on it"));
	Again->BreakAllNodeLinks();

	// A Transient variable isn't the match's to keep
	const int32 Step = FBlueprintEditorUtils::FindNewVariableIndex(Guard.Blueprint, TEXT("Step"));
	Guard.Blueprint->NewVariables[Step].PropertyFlags |= CPF_Transient;
	Guard.Compile();
	Check(!FPurrBuild::Build(World) && Machine->ErrorMsg.Contains(TEXT("Step is Transient")), TEXT("a machine over a Transient variable is refused"));
	Guard.Blueprint->NewVariables[Step].PropertyFlags &= ~CPF_Transient;

	// Unwired, the node keeps its enum and its states' wires (another enum is picked in its Details)
	UEdGraphPin* State = FDrawing::Pin(Machine, TEXT("State"), EGPD_Input);
	UEdGraphPin* Gave = State->LinkedTo[0];
	GetDefault<S>()->BreakSinglePinLink(Gave, State);
	const UEdGraphPin* Simulated = Machine->PartPin(TEXT("First"), TEXT("Simulate"));
	Check(Machine->Enum == StaticEnum<EStep>() && Simulated && Simulated->LinkedTo.Num(), TEXT("a State Machine node unwired keeps its enum and its states' wires"));
	Check(GetDefault<S>()->TryCreateConnection(Gave, FDrawing::Pin(Machine, TEXT("State"), EGPD_Input)), TEXT("...and is wired again"));

	// Enter ticked off with a wire on Second's: no state's any more, so not written; a pin Unreal keeps for the wire is said
	Machine->bEnters = false;
	Machine->ReconstructNode();
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Guard.Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Guard.Blueprint, EBlueprintCompileOptions::SkipGarbageCollection);
	const bool bKept = Guard.Blueprint->Status == BS_Error;
	Check(!Machine->PartPin(TEXT("Second"), TEXT("Enter")) && (bKept ? Machine->ErrorMsg.Contains(TEXT("no Enter_Second pin anymore")) : FPurrBuild::Build(World)),
		TEXT("a part ticked off isn't written, and a wire left on it is said on the node"));
	Machine->bEnters = true;
	Machine->ReconstructNode();
	Guard.Compile();
	Actor->Destroy();
}

// Unreal lets a struct of this name map a key with no local player, which a commandlet hasn't
struct FInputTestHelper
{
	static void Map(UEnhancedPlayerInput& Input, const FEnhancedActionKeyMapping& Mapping)
	{
		Input.AddMapping(Mapping);
	}
};

// Enhanced Input's actions: a C++ class's by the property its Blueprint sets, and a graph's by the asset on its node
static void CheckActions(UPurrMatch* Match, UWorld* World)
{
	UInputAction* Move = TestAction(TEXT("IA_Move"), EInputActionValueType::Axis2D);
	UInputAction* Jump = TestAction(TEXT("IA_Jump"), EInputActionValueType::Boolean);
	UInputAction* Lift = TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D);
	FDrawing Ace(TEXT("BP_Ace"), AAce::StaticClass());
	for (const TCHAR* Name : { TEXT("Presses"), TEXT("Downs") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Ace.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	FBlueprintEditorUtils::AddMemberVariable(Ace.Blueprint, TEXT("Which"), FDrawing::Type(S::PC_Object, UInputAction::StaticClass()));
	Ace.Compile();
	UEdGraphNode* Joined = Ace.Event(TEXT("OnPlayerJoined"));
	UEdGraphNode* Give = Ace.Call(ASimulatedActor::StaticClass(), TEXT("GiveOwnership"));
	Ace.Wire(Joined, TEXT("Player"), Give, TEXT("Player"));
	Ace.Then(Joined, Give);
	UEdGraphNode* Last = Ace.Event(TEXT("SimulatedTickWithOwner"));
	for (const bool bByNode : { true, false }) // Presses by the asset on the node, Downs by a variable that holds it
	{
		const TCHAR* Name = bByNode ? TEXT("Presses") : TEXT("Downs");
		UEdGraphNode* Is = Ace.Call(UPurrInputNodes::StaticClass(), bByNode ? TEXT("MatchActionStarted") : TEXT("MatchActionTriggered"));
		if (bByNode)
		{
			GetDefault<S>()->TrySetDefaultObject(*Ace.Pin(Is, TEXT("Action"), EGPD_Input), Jump);
		}
		else
		{
			Ace.Wire(Ace.Get(TEXT("Which")), TEXT("Which"), Is, TEXT("Action"));
		}
		UEdGraphNode* One = Ace.Call(UKismetMathLibrary::StaticClass(), TEXT("Conv_BoolToInt"));
		Ace.Wire(Is, TEXT("ReturnValue"), One, TEXT("InBool"));
		UEdGraphNode* Sum = Ace.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Ace.Wire(Ace.Get(Name), Name, Sum, TEXT("A"));
		Ace.Wire(One, TEXT("ReturnValue"), Sum, TEXT("B"));
		UEdGraphNode* Set = Ace.Set(Name);
		Ace.Wire(Sum, TEXT("ReturnValue"), Set, Name);
		Ace.Then(Last, Set);
		Last = Set;
	}
	UClass* Class = Ace.Compile();
	AAce* Pilot = World->SpawnActor<AAce>(Class, FVector::ZeroVector, FRotator::ZeroRotator);
	Pilot->MoveAction = Move;
	Pilot->JumpAction = Jump;
	FindFProperty<FObjectProperty>(Class, TEXT("Which"))->SetObjectPropertyValue_InContainer(Pilot, Jump);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("code that reads Input Actions builds"));

	APlayerController* Player = World->SpawnActor<APlayerController>();
	UEnhancedPlayerInput* Input = NewObject<UEnhancedPlayerInput>(Player);
	Player->PlayerInput = Input;
	Match->UseInputOf(Player);
	// Frames as long as Seconds. Jump is said in the first Held of them
	auto Frames = [&](int32 Count, float Seconds, int32 Held, const FVector2D& Going)
	{
		for (int32 Frame = 0; Frame < Count; Frame++)
		{
			if (Frame < Held)
			{
				Input->InjectInputForAction(Jump, FInputActionValue(true));
			}
			Input->InjectInputForAction(Move, FInputActionValue(Going));
			Input->InjectInputForAction(Lift, FInputActionValue(Going.IsZero() ? 0.0f : 0.5f));
			Input->ProcessInputStack({}, Seconds, false);
			Match->Advance(Seconds);
		}
	};
	Frames(20, 1 / 60.0f, 0, FVector2D::ZeroVector);
	Check(Pilot->IsOwner() && Pilot->Went.IsZero() && Pilot->Jumps == 0, TEXT("at rest they are nothing"));
	Frames(10, 1 / 60.0f, 4, FVector2D(0.25, -0.5));
	Frames(10, 1 / 60.0f, 0, FVector2D::ZeroVector);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      went %s jumps %d held %d lift %f rolls %d presses %d downs %d"), *Pilot->Went.ToString(), Pilot->Jumps, Pilot->Held, Pilot->Lift, Pilot->Rolls,
		Read<int32>(Pilot, TEXT("Presses")), Read<int32>(Pilot, TEXT("Downs")));
	Check(FMath::IsNearlyEqual(Pilot->Went.X, 10 * 0.25 * (1 + 1 / 60.0), 0.01) && FMath::IsNearlyEqual(Pilot->Went.Y, -10 * 0.5 * (1 + 1 / 60.0), 0.01), TEXT("Axis2D is the action's value, each tick"));
	Check(FMath::IsNearlyEqual(Pilot->Lift, 5.0f, 0.01f), TEXT("and Axis one's that a path names"));
	Check(Pilot->Jumps == 1 && Pilot->Held == 4 && Pilot->Rolls == 1, TEXT("an action is pressed once, down while it's held, and let go once"));
	Check(Read<int32>(Pilot, TEXT("Presses")) == 1 && Read<int32>(Pilot, TEXT("Downs")) == 4, TEXT("in a graph too, by its asset or by a variable"));
	Frames(8, 1 / 480.0f, 1, FVector2D::ZeroVector); // A tick is eight frames of these
	Frames(20, 1 / 60.0f, 0, FVector2D::ZeroVector);
	Check(Pilot->Jumps == 2, TEXT("one pressed for less than a tick isn't lost"));
	// No key is mapped to any yet, so what they say isn't known, and nothing is cut
	Frames(1, 1 / 60.0f, 0, FVector2D(8, 0));
	Frames(10, 1 / 60.0f, 0, FVector2D::ZeroVector);
	const double Before = Pilot->Went.X;
	Check(Before > 8, TEXT("an action with no key mapped to it says any number"));
	Match->Stop();

	// Mapped to a stick and keys, what comes in is held to 1 a part. The mouse says more
	UPackage* In = CreatePackage(TEXT("/Game/Input/IMC_Pilot"));
	UInputMappingContext* Keys = NewObject<UInputMappingContext>(In, TEXT("IMC_Pilot"), RF_Public | RF_Standalone | RF_MarkAsRootSet);
	FAssetRegistryModule::AssetCreated(Keys);
	Keys->MapKey(Move, EKeys::Gamepad_Left2D).Modifiers.Add(NewObject<UInputModifierDeadZone>(Keys));
	Keys->MapKey(Move, EKeys::A).Modifiers.Add(NewObject<UInputModifierNegate>(Keys));
	Keys->MapKey(Move, EKeys::W).Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Keys));
	Keys->MapKey(Lift, EKeys::Gamepad_RightTriggerAxis);
	auto Limits = [&](const TCHAR* Which) // What the match is built with
	{
		TArray<FString> Lines;
		Lines.Add(TEXT("action\tAPilot\tMoveAction\tAPilot_MoveAction"));
		Lines.Add(TEXT("asset\t/Game/Input/IA_Lift.IA_Lift\tLift"));
		FPurrActionLimits Of(Lines);
		Of.Take(Pilot);
		return Of.Text().Contains(FString(Which) + TEXT(" = 1.0;"));
	};
	Check(Limits(TEXT("APilot_MoveAction")) && Limits(TEXT("Lift")), TEXT("an action of sticks, triggers and keys goes to 1"));
	Move->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
	Check(!Limits(TEXT("APilot_MoveAction")) && Limits(TEXT("Lift")), TEXT("...and one that adds its keys up to any number"));
	Move->AccumulationBehavior = EInputActionAccumulationBehavior::TakeHighestAbsoluteValue;
	UInputModifierScalar* Scale = NewObject<UInputModifierScalar>(Move);
	Move->Modifiers.Add(Scale);
	const bool bSame = Limits(TEXT("APilot_MoveAction"));
	Scale->Scalar = FVector(1, 2, 1);
	Check(bSame && !Limits(TEXT("APilot_MoveAction")), TEXT("...and one that's scaled past 1"));
	Move->Modifiers.Reset();
	Keys->MapKey(Lift, EKeys::MouseY);
	Check(Limits(TEXT("APilot_MoveAction")) && !Limits(TEXT("Lift")), TEXT("...and one of the mouse"));
	Pilot->Went = FVector::ZeroVector;
	Pilot->Lift = 0;
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("with keys mapped it builds again"));
	Match->UseInputOf(Player);
	Frames(20, 1 / 60.0f, 0, FVector2D::ZeroVector);
	const FVector Rest = Pilot->Went;
	Frames(10, 1 / 60.0f, 0, FVector2D(1000, -1));
	Frames(10, 1 / 60.0f, 0, FVector2D::ZeroVector);
	const FVector Gone = Pilot->Went - Rest;
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      went %s before and %s held"), *FString::SanitizeFloat(Before), *Gone.ToString());
	Check(FMath::IsNearlyEqual(Gone.X, 10 * (1 + 1 / 60.0), 0.01) && FMath::IsNearlyEqual(Gone.Y, -10 * (1 + 1 / 60.0), 0.01), TEXT("a client that says 1000 of a stick goes as one that says 1, and both parts at 1 stay so"));

	// The mouse says how far it went since the last frame: a tick has all its frames', and the next none of them
	FInputTestHelper::Map(*Input, FEnhancedActionKeyMapping(Lift, EKeys::MouseY));
	Frames(8, 1 / 60.0f, 0, FVector2D::ZeroVector);
	const float Still = Pilot->Lift;
	float Said = 0;
	for (int32 Frame = 0; Frame < 32; Frame++)
	{
		Input->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::MouseY, 2.0f, 1 / 480.0f, 1, 0));
		Input->ProcessInputStack({}, 1 / 480.0f, false);
		Said += Input->GetActionValue(Lift).Get<float>();
		Match->Advance(1 / 480.0f); // A tick is eight frames of these
	}
	Frames(20, 1 / 60.0f, 0, FVector2D::ZeroVector);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the mouse said %f, the match has %f"), Said, Pilot->Lift - Still);
	Check(Said > 1 && FMath::IsNearlyEqual(Pilot->Lift - Still, Said, 0.01f), TEXT("an action of the mouse has what it moved in all of a tick's frames, once"));
	Match->Stop();
	Keys->UnmapAll();
	Match->UseInputOf(nullptr);
	Player->Destroy();
	Pilot->Destroy();
}

// The level's own collision, bodies of C++ and of a Blueprint that code spawns, and a trace in a graph
static void CheckBodies(UPurrMatch* Match, UWorld* World)
{
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator(0, 90, 0));
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(10, 10, 1));
	FDrawing Ball(TEXT("BP_Ball"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* Parts = Ball.Blueprint->SimpleConstructionScript;
	for (const float Up : { 0.0f, 40.0f }) // Two of a kind: a snowman, its root the lower
	{
		USCS_Node* Node = Parts->CreateNode(USphereComponent::StaticClass(), *FString::Printf(TEXT("Ball%d"), int32(Up)));
		USphereComponent* Sphere = CastChecked<USphereComponent>(Node->ComponentTemplate);
		Sphere->SetSphereRadius(25);
		Sphere->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Sphere->SetRelativeLocation(FVector(0, 0, Up));
		Up > 0 ? Parts->GetRootNodes()[0]->AddChildNode(Node) : Parts->AddNode(Node);
	}
	USCS_Node* Body = Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body"));
	CastChecked<UPurrBodyComponent>(Body->ComponentTemplate)->bLockXRotation = true;
	CastChecked<UPurrBodyComponent>(Body->ComponentTemplate)->bLockYRotation = true;
	Parts->AddNode(Body);
	FBlueprintEditorUtils::AddMemberVariable(Ball.Blueprint, TEXT("Far"), FDrawing::Type(S::PC_Real));
	FBlueprintEditorUtils::AddMemberVariable(Ball.Blueprint, TEXT("Speed"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
	FBlueprintEditorUtils::AddMemberVariable(Ball.Blueprint, TEXT("Near"), FDrawing::Type(S::PC_Int));
	Ball.Compile();
	UEdGraphNode* Tick = Ball.Event(TEXT("SimulatedTick"));
	UEdGraphNode* Trace = Ball.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchLineTrace"));
	UEdGraphNode* At = Ball.Call(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
	Ball.Wire(At, TEXT("ReturnValue"), Trace, TEXT("Start"));
	Ball.Say(Trace, TEXT("End"), TEXT("300,0,-1000"));
	Ball.Then(Tick, Trace);
	UEdGraphNode* Break = Ball.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
	Ball.Wire(Trace, TEXT("Hit"), Break, TEXT("Hit"));
	UEdGraphNode* Far = Ball.Set(TEXT("Far"));
	Ball.Wire(Break, TEXT("Distance"), Far, TEXT("Far"));
	Ball.Then(Trace, Far);
	UEdGraphNode* Push = Ball.Call(UPurrBodyComponent::StaticClass(), TEXT("AddForce"));
	Ball.Wire(Ball.Get(TEXT("Body")), TEXT("Body"), Push, TEXT("self"));
	Ball.Say(Push, TEXT("Force"), TEXT("0,0,1"));
	Ball.Then(Far, Push);
	UEdGraphNode* Goes = Ball.Call(UPurrBodyComponent::StaticClass(), TEXT("GetPhysicsLinearVelocity"));
	Ball.Wire(Ball.Get(TEXT("Body")), TEXT("Body"), Goes, TEXT("self"));
	UEdGraphNode* Speed = Ball.Set(TEXT("Speed"));
	Ball.Wire(Goes, TEXT("ReturnValue"), Speed, TEXT("Speed"));
	Ball.Then(Push, Speed);
	UEdGraphNode* Around = Ball.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSphereOverlapActors"));
	Ball.Say(Around, TEXT("Location"), TEXT("0,0,100"));
	Ball.Say(Around, TEXT("Radius"), TEXT("200"));
	Ball.Choose(Around, TEXT("Class"), ACrate::StaticClass());
	Ball.Then(Speed, Around);
	UEdGraphNode* Count = Ball.Array(TEXT("Array_Length"));
	Ball.Wire(Around, TEXT("Found"), Count, TEXT("TargetArray"));
	UEdGraphNode* Near = Ball.Set(TEXT("Near"));
	Ball.Wire(Count, TEXT("ReturnValue"), Near, TEXT("Near"));
	Ball.Then(Around, Near);
	UClass* Class = Ball.Compile();

	ACrate* Crate = World->SpawnActor<ACrate>(FVector(0, 0, 100), FRotator::ZeroRotator);
	ALift* Lift = World->SpawnActor<ALift>(FVector(0, 0, 0), FRotator::ZeroRotator);
	Lift->Crate = Crate;
	Lift->Drops = Class;
	Check(FPurrBuild::Build(World), TEXT("a level with collision and bodies builds"));
	// From here none of Unreal's own collision is made for a simulated Actor, which the match has no use for
	TGuardValue<bool> Own(GetMutableDefault<UPurrSettings>()->bUnrealCollision, false);
	Check(Match->Start(FString()), TEXT("and starts with Unreal Collision off"));
	auto Until = [&](int32 Ticks)
	{
		for (int32 Frame = 0; Frame < 400 && Lift->Ticks < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	};
	Until(10);
	ASimulatedActor* Snowman = nullptr;
	for (TActorIterator<ASimulatedActor> It(World, Class); It; ++It)
	{
		Snowman = *It;
	}
	const double Falling = Snowman ? Read<FVector>(Snowman, TEXT("Speed")).Z : 0;
	Until(58);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      crate %s touches %d entered %d, snowman %s falling %f far %f"), *Crate->GetActorLocation().ToString(), Crate->Touches, Lift->Entered,
		Snowman ? *Snowman->GetActorLocation().ToString() : TEXT("none"), Falling, Snowman ? Read<double>(Snowman, TEXT("Far")) : 0);
	Check(FMath::IsNearlyEqual(Crate->GetActorLocation().Z, 50.0, 0.5) && Crate->Touches == 2, TEXT("a crate falls on the level's own floor"));
	Check(Lift->Entered == 1, TEXT("and enters what overlaps"));
	Check(Snowman && Read<int32>(Snowman, TEXT("Near")) == 1, TEXT("a graph finds the one crate in a ball, and none of the rest"));
	Until(80);
	Check(Crate->GetActorLocation().Y > 50 && FMath::IsNearlyEqual(Crate->GetActorLocation().Z, 400.0, 5.0), TEXT("a crate goes where code puts it, and as an impulse sends it"));
	Until(112);
	Check(Snowman && Falling < -50 && FMath::IsNearlyEqual(Snowman->GetActorLocation().Z, 25.0, 0.5), TEXT("a Blueprint's body that code spawned falls there too"));
	Check(Snowman && FMath::IsNearlyEqual(Read<double>(Snowman, TEXT("Far")), 25.0, 1.0), TEXT("its graph's trace meets the floor, not itself"));
	Check(FMath::IsNearlyEqual(Lift->GetActorLocation().Z, 300.0, 0.1), TEXT("a kinematic one goes where code moves it"));
	Check(FMath::IsNearlyEqual(Lift->Top, 90.0f, 0.5f), TEXT("with both of its shapes"));
	const auto Traced = [World](const AActor* One) // By Unreal's own
	{
		FHitResult Hit;
		const FVector At = One->GetActorLocation();
		return World->LineTraceSingleByChannel(Hit, At + FVector(0, 500, 0), At, ECC_Visibility) && Hit.GetActor() == One;
	};
	const auto Bodies = [](const AActor* One)
	{
		int32 Made = 0;
		TInlineComponentArray<UPrimitiveComponent*> All(One);
		for (const UPrimitiveComponent* Part : All) Made += Part->IsPhysicsStateCreated();
		return Made;
	};
	Check(Traced(Crate) && Bodies(Crate) > 0, TEXT("one made while Unreal Collision was on is met by Unreal's own trace"));
	Check(Snowman && !Traced(Snowman) && Bodies(Snowman) == 0 && Snowman->GetActorEnableCollision(), TEXT("a Blueprint's made with it off isn't"));
	if (USphereComponent* Low = Snowman ? Snowman->FindComponentByClass<USphereComponent>() : nullptr)
	{
		Low->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Check(Traced(Snowman) && Bodies(Snowman) == 1, TEXT("until code turns a component's on, that one alone"));
	}
	Match->Stop();
	for (const bool bOwn : { false, true })
	{
		GetMutableDefault<UPurrSettings>()->bUnrealCollision = bOwn;
		ACrate* Other = World->SpawnActor<ACrate>(FVector(3000, 0, 100), FRotator::ZeroRotator);
		Check(Traced(Other) == bOwn && (Bodies(Other) > 0) == bOwn, bOwn ? TEXT("and with it on one of C++ is") : TEXT("nor is one of C++"));
		Other->UnregisterAllComponents(); // As one the match doesn't show rests, and is shown again
		Other->RegisterAllComponents();
		Check(Traced(Other) == bOwn, TEXT("nor otherwise once it has rested"));
		Other->Destroy();
	}
	Crate->Destroy();
	Lift->Destroy();
	Floor->Destroy();
}

// Cars on their wheels: of C++ (compiler/unreal/tests/wheels), one of them at twice the size, and of a Blueprint that code
// spawns, whose graph drives it and whose tires are meshes under its wheels, which would hold it up if they were its shapes
static void CheckWheels(UPurrMatch* Match, UWorld* World)
{
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(200, 200, 1));
	FDrawing Buggy(TEXT("BP_Buggy"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* Parts = Buggy.Blueprint->SimpleConstructionScript;
	USCS_Node* Box = Parts->CreateNode(UBoxComponent::StaticClass(), TEXT("Box"));
	CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetBoxExtent(FVector(200, 90, 10));
	CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Parts->AddNode(Box);
	Parts->AddNode(Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body")));
	for (int32 i = 0; i < 4; i++)
	{
		USCS_Node* Node = Parts->CreateNode(UPurrWheelComponent::StaticClass(), *FString::Printf(TEXT("Wheel%d"), i));
		UPurrWheelComponent* Wheel = CastChecked<UPurrWheelComponent>(Node->ComponentTemplate);
		Wheel->WheelRadius = 35;
		Wheel->SetRelativeLocation(FVector(i < 2 ? 130 : -130, i % 2 ? 80 : -80, -30));
		Box->AddChildNode(Node);
		USCS_Node* Tire = Parts->CreateNode(UStaticMeshComponent::StaticClass(), *FString::Printf(TEXT("Tire%d"), i));
		UStaticMeshComponent* Mesh = CastChecked<UStaticMeshComponent>(Tire->ComponentTemplate);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Mesh->SetRelativeRotation(FRotator(0, 0, 90));
		Mesh->SetRelativeScale3D(FVector(0.7, 0.7, 0.2));
		Node->AddChildNode(Tire);
	}
	FBlueprintEditorUtils::AddMemberVariable(Buggy.Blueprint, TEXT("Kept"), FDrawing::Type(S::PC_Object, UPurrWheelComponent::StaticClass()));
	FBlueprintEditorUtils::AddMemberVariable(Buggy.Blueprint, TEXT("Turns"), FDrawing::Type(S::PC_Real));
	FBlueprintEditorUtils::AddMemberVariable(Buggy.Blueprint, TEXT("Count"), FDrawing::Type(S::PC_Int));
	Buggy.Compile();
	UEdGraphNode* Last = Buggy.Event(TEXT("SimulatedTick"));
	for (const TCHAR* Name : { TEXT("Wheel2"), TEXT("Wheel3") })
	{
		UEdGraphNode* Drive = Buggy.Call(UPurrWheelComponent::StaticClass(), TEXT("SetDriveTorque"));
		Buggy.Wire(Buggy.Get(Name), Name, Drive, TEXT("self"));
		Buggy.Say(Drive, TEXT("NewtonMeters"), TEXT("300"));
		Buggy.Then(Last, Drive);
		Last = Drive;
	}
	UEdGraphNode* Keep = Buggy.Set(TEXT("Kept"));
	Buggy.Wire(Buggy.Get(TEXT("Wheel2")), TEXT("Wheel2"), Keep, TEXT("Kept"));
	Buggy.Then(Last, Keep);
	UEdGraphNode* Rolls = Buggy.Call(UPurrWheelComponent::StaticClass(), TEXT("GetRPM"));
	Buggy.Wire(Buggy.Get(TEXT("Kept")), TEXT("Kept"), Rolls, TEXT("self"));
	UEdGraphNode* Turns = Buggy.Set(TEXT("Turns"));
	Buggy.Wire(Rolls, TEXT("ReturnValue"), Turns, TEXT("Turns"));
	Buggy.Then(Keep, Turns);
	Last = Turns;
	UEdGraphNode* Its = Buggy.Call(AActor::StaticClass(), TEXT("K2_GetComponentsByClass"));
	Buggy.Choose(Its, TEXT("ComponentClass"), UPurrWheelComponent::StaticClass());
	if (Its->FindPin(S::PN_Execute, EGPD_Input)) // One in the row, where Unreal doesn't have it pure
	{
		Buggy.Then(Last, Its);
		Last = Its;
	}
	UEdGraphNode* Many = Buggy.Array(TEXT("Array_Length"));
	Buggy.Wire(Its, TEXT("ReturnValue"), Many, TEXT("TargetArray"));
	UEdGraphNode* Count = Buggy.Set(TEXT("Count"));
	Buggy.Wire(Many, TEXT("ReturnValue"), Count, TEXT("Count"));
	Buggy.Then(Last, Count);
	UClass* Class = Buggy.Compile();

	ACar* Car = World->SpawnActor<ACar>(FVector(0, 0, 82), FRotator::ZeroRotator);
	ACar* Bigs[2];
	for (int32 i = 0; i < 2; i++)
	{
		Bigs[i] = World->SpawnActor<ACar>(FVector(0, 1000 + 1000 * i, 150), FRotator::ZeroRotator);
		Bigs[i]->SetActorScale3D(FVector(2));
		Bigs[i]->bQuiet = true;
	}
	AMechanic* Mechanic = World->SpawnActor<AMechanic>();
	Mechanic->Car = Car;
	Mechanic->Big = Bigs[0];
	Mechanic->Made = Bigs[1];
	Mechanic->Drops = Class;
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with cars builds"));
	auto Until = [&](int32 Ticks)
	{
		for (int32 Frame = 0; Frame < 600 && Mechanic->Ticks < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	};
	const UPurrWheelComponent* Front = Car->FrontLeft;
	Until(38);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a wheel at %s, one twice as big at %s"), *Front->GetComponentLocation().ToString(), *Bigs[0]->FrontLeft->GetComponentLocation().ToString());
	Check(Front->IsGrounded() && Front->GetComponentLocation().Equals(FVector(130, -80, 35), 1.0), TEXT("a car stands on its wheels, and each is seen where the match has it"));
	Check(Bigs[0]->FrontLeft->GetComponentLocation().Equals(FVector(260, 840, 70), 1.5) && FMath::IsNearlyEqual(Bigs[0]->FrontLeft->GetWheelRadius(), 35.0f, 0.01f), TEXT("one twice as big stands on wheels twice as big"));
	Until(89);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      drove to %s, a wheel at %f rpm"), *Car->GetActorLocation().ToString(), Front->GetRPM());
	Check(Car->GetActorLocation().X > 20 && Front->GetRPM() > 10, TEXT("it drives where C++ has it go, and its wheels roll"));
	Until(100);
	const double Steered = FRotator::NormalizeAxis(Front->GetRightVector().Rotation().Yaw - Car->GetActorRightVector().Rotation().Yaw);
	Check(FMath::IsNearlyEqual(Front->GetSteerAngle(), 10.0f, 0.01f) && FMath::IsNearlyEqual(Steered, 10.0, 0.5), TEXT("and steer, as they're seen"));
	Until(125);
	Check(Car->Skidded.Get() == Front, TEXT("a VIEW_CALL is handed the Actor's own wheel"));
	ASimulatedActor* Spawned = nullptr;
	for (TActorIterator<ASimulatedActor> It(World, Class); It; ++It)
	{
		Spawned = *It;
	}
	TInlineComponentArray<UPurrWheelComponent*> Wheels(Spawned);
	float Holds = 0;
	const UPurrWheelComponent* Second = nullptr;
	for (const UPurrWheelComponent* Wheel : Wheels)
	{
		Holds += Wheel->GetGroundForce();
		Second = Wheel->GetName() == TEXT("Wheel2") ? Wheel : Second;
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a Blueprint's at %s, its %d wheels hold %f N"), Spawned ? *Spawned->GetActorLocation().ToString() : TEXT("none"), Wheels.Num(), Holds);
	Check(Second && FMath::IsNearlyEqual(Holds, 1440 * 9.8f, 1440 * 9.8f * 0.05f), TEXT("a Blueprint's car that code spawned stands on its wheels, and not on the meshes under them"));
	Check(Spawned && Spawned->GetActorLocation().X > 20 && Read<double>(Spawned, TEXT("Turns")) > 10 && Read<int32>(Spawned, TEXT("Count")) == 4, TEXT("and its graph drives it, reads a wheel and counts them"));
	Check(Second && FindFProperty<FObjectProperty>(Class, TEXT("Kept"))->GetObjectPropertyValue_InContainer(Spawned) == Second, TEXT("a variable that points at one is seen pointing at it"));
	if (Second)
	{
		Spawned->RerunConstructionScripts(); // As the editor does when something of it is changed in its Details
		Until(130);
		const UPurrWheelComponent* Again = Cast<UPurrWheelComponent>(FindFProperty<FObjectProperty>(Class, TEXT("Kept"))->GetObjectPropertyValue_InContainer(Spawned));
		Check(Again && Again != Second && Again->GetName() == TEXT("Wheel2") && Again->IsGrounded() && Again->GetRPM() > 10, TEXT("and one Unreal made again is the match's wheel too"));
	}
	Match->Stop();

	// Said in the Output Log, which unreal/tests/run.mjs reads
	FDrawing Cart(TEXT("BP_Cart"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* On = Cart.Blueprint->SimpleConstructionScript;
	On->AddNode(On->CreateNode(UPurrWheelComponent::StaticClass(), TEXT("Lonely")));
	AActor* Alone = World->SpawnActor<AActor>(Cart.Compile());
	FPurrBuild::Build(World);
	for (AActor* One : TArray<AActor*>({ Alone, Mechanic, Bigs[0], Bigs[1], Car, Floor }))
	{
		One->Destroy();
	}
}

// Cars driven by their pedals (UPurrCarComponent): of C++ (compiler/unreal/tests/cars), and of a Blueprint whose graph says
// what they do and reads how fast it goes
static void CheckCars(UPurrMatch* Match, UWorld* World)
{
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(1000, 1000, 1));
	FDrawing Kart(TEXT("BP_Kart"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* Parts = Kart.Blueprint->SimpleConstructionScript;
	USCS_Node* Box = Parts->CreateNode(UBoxComponent::StaticClass(), TEXT("Box"));
	CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetBoxExtent(FVector(200, 90, 10));
	CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Parts->AddNode(Box);
	Parts->AddNode(Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body")));
	USCS_Node* Pedals = Parts->CreateNode(UPurrCarComponent::StaticClass(), TEXT("Pedals"));
	CastChecked<UPurrCarComponent>(Pedals->ComponentTemplate)->TopSpeed = 500;
	CastChecked<UPurrCarComponent>(Pedals->ComponentTemplate)->Drive = EPurrCarDrive::All;
	Parts->AddNode(Pedals);
	for (int32 i = 0; i < 4; i++)
	{
		USCS_Node* Node = Parts->CreateNode(UPurrWheelComponent::StaticClass(), *FString::Printf(TEXT("Wheel%d"), i));
		UPurrWheelComponent* Wheel = CastChecked<UPurrWheelComponent>(Node->ComponentTemplate);
		Wheel->WheelRadius = 35;
		Wheel->SetRelativeLocation(FVector(i < 2 ? 130 : -130, i % 2 ? 80 : -80, -30));
		Box->AddChildNode(Node);
	}
	FBlueprintEditorUtils::AddMemberVariable(Kart.Blueprint, TEXT("Goes"), FDrawing::Type(S::PC_Real));
	Kart.Compile();
	UEdGraphNode* Last = Kart.Event(TEXT("SimulatedTick"));
	for (const TPair<const TCHAR*, const TCHAR*>& Pedal : { TPair<const TCHAR*, const TCHAR*>(TEXT("Throttle"), TEXT("1")), TPair<const TCHAR*, const TCHAR*>(TEXT("Steer"), TEXT("-0.5")) })
	{
		UEdGraphNode* Sets = Kart.Set(Pedal.Key, UPurrCarComponent::StaticClass());
		Kart.Wire(Kart.Get(TEXT("Pedals")), TEXT("Pedals"), Sets, TEXT("self"));
		Kart.Say(Sets, Pedal.Key, Pedal.Value);
		Kart.Then(Last, Sets);
		Last = Sets;
	}
	UEdGraphNode* Speed = Kart.Add<UK2Node_VariableGet>([](UK2Node_VariableGet* Node) { Node->VariableReference.SetExternalMember(TEXT("Speed"), UPurrCarComponent::StaticClass()); });
	Kart.Wire(Kart.Get(TEXT("Pedals")), TEXT("Pedals"), Speed, TEXT("self"));
	UEdGraphNode* Goes = Kart.Set(TEXT("Goes"));
	Kart.Wire(Speed, TEXT("Speed"), Goes, TEXT("Goes"));
	Kart.Then(Last, Goes);
	UClass* Class = Kart.Compile();

	APedalCar* Racer = World->SpawnActor<APedalCar>(FVector(0, 0, 82), FRotator::ZeroRotator);
	ATuner* Tuner = World->SpawnActor<ATuner>();
	Tuner->Racer = Racer;
	AActor* Drawn = World->SpawnActor<AActor>(Class, FVector(0, 5000, 82), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with cars driven by their pedals builds"));
	auto Until = [&](int32 Ticks)
	{
		for (int32 Frame = 0; Frame < 600 && Racer->Ticks < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	};
	Until(30);
	Check(Racer->Car->BrakeForce == 800 && Racer->Car->TopSpeed == 1500, TEXT("a car's settings are the match's, as code changed them"));
	Until(90);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      C++'s goes at %f to %s, a Blueprint's at %f to %s"), Racer->Car->Speed, *Racer->GetActorLocation().ToString(), Read<double>(Drawn, TEXT("Goes")), *Drawn->GetActorLocation().ToString());
	Check(Racer->Car->Speed > 500 && Racer->GetActorLocation().X > 200, TEXT("the throttle drives it, and this machine reads how fast"));
	Until(120);
	Check(Racer->FrontLeft->GetSteerAngle() > 5 && Racer->GetActorRotation().Yaw > 5 && Racer->GetActorLocation().Y > 20, TEXT("it steers to the right above 0"));
	const double Went = Read<double>(Drawn, TEXT("Goes"));
	Check(Went > 300 && Went < 501 && Drawn->GetActorRotation().Yaw < -5, TEXT("and a Blueprint's graph drives one as its Details have it, to the left"));
	Until(290);
	Check(Racer->Car->Speed == 0, TEXT("its brakes stop it"));
	Match->Stop();

	// Said in the Output Log, which unreal/tests/run.mjs reads
	FDrawing Sled(TEXT("BP_Sled"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* On = Sled.Blueprint->SimpleConstructionScript;
	On->AddNode(On->CreateNode(UPurrCarComponent::StaticClass(), TEXT("Wheelless")));
	AActor* Alone = World->SpawnActor<AActor>(Sled.Compile());
	FPurrBuild::Build(World);
	for (AActor* One : TArray<AActor*>({ Alone, Drawn, Tuner, Racer, Floor }))
	{
		One->Destroy();
	}
}

// What the match says of the player's screen and camera, beside what Unreal says of the same
static void CheckCameras(UGameInstance* Game, UPurrMatch* Match, UWorld* World)
{
	FDrawing Gaze(TEXT("BP_Gaze"), ASimulatedActor::StaticClass());
	const FEdGraphPinType Vector = FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()), Turn = FDrawing::Type(S::PC_Struct, TBaseStructure<FRotator>::Get());
	for (const TCHAR* Name : { TEXT("From"), TEXT("Way"), TEXT("CornerFrom"), TEXT("CornerWay"), TEXT("Eye"), TEXT("Seen"), TEXT("Met") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Gaze.Blueprint, Name, Vector);
	}
	for (const TCHAR* Name : { TEXT("Turned"), TEXT("SeenTurned"), TEXT("Control") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Gaze.Blueprint, Name, Turn);
	}
	for (const TCHAR* Name : { TEXT("X"), TEXT("Y"), TEXT("Fov"), TEXT("TouchX"), TEXT("TouchY") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Gaze.Blueprint, Name, FDrawing::Type(S::PC_Real));
	}
	for (const TCHAR* Name : { TEXT("Wide"), TEXT("Tall"), TEXT("Taps") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Gaze.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	for (const TCHAR* Name : { TEXT("Pointed"), TEXT("InSight"), TEXT("Behind"), TEXT("Hit"), TEXT("HitCorner"), TEXT("Flat"), TEXT("Touching"), TEXT("HitTouch") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Gaze.Blueprint, Name, FDrawing::Type(S::PC_Boolean));
	}
	FBlueprintEditorUtils::AddMemberVariable(Gaze.Blueprint, TEXT("Pixel"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector2D>::Get()));
	Gaze.Compile();
	UEdGraphNode* Joined = Gaze.Event(TEXT("OnPlayerJoined"));
	UEdGraphNode* Give = Gaze.Call(ASimulatedActor::StaticClass(), TEXT("GiveOwnership"));
	Gaze.Wire(Joined, TEXT("Player"), Give, TEXT("Player"));
	Gaze.Then(Joined, Give);
	UEdGraphNode* Last = Gaze.Event(TEXT("SimulatedTickWithOwner"));
	auto Ask = [&](FName Name)
	{
		UEdGraphNode* Node = Gaze.Call(UPurrInputNodes::StaticClass(), Name);
		Gaze.Then(Last, Node);
		return Last = Node;
	};
	auto Set = [&](UEdGraphNode* From, const TCHAR* Out, const TCHAR* Name)
	{
		UEdGraphNode* Node = Gaze.Set(Name);
		Gaze.Wire(From, Out, Node, Name);
		Gaze.Then(Last, Node);
		Last = Node;
	};
	UEdGraphNode* Mouse = Ask(TEXT("MatchDeprojectMousePositionToWorld"));
	Set(Mouse, TEXT("ReturnValue"), TEXT("Pointed"));
	Set(Mouse, TEXT("WorldLocation"), TEXT("From"));
	Set(Mouse, TEXT("WorldDirection"), TEXT("Way"));
	UEdGraphNode* Corner = Ask(TEXT("MatchDeprojectScreenPositionToWorld"));
	Gaze.Say(Corner, TEXT("ScreenX"), TEXT("20"));
	Gaze.Say(Corner, TEXT("ScreenY"), TEXT("700"));
	Set(Corner, TEXT("WorldLocation"), TEXT("CornerFrom"));
	Set(Corner, TEXT("WorldDirection"), TEXT("CornerWay"));
	UEdGraphNode* Place = Ask(TEXT("MatchProjectWorldLocationToScreen"));
	Gaze.Say(Place, TEXT("WorldLocation"), TEXT("900,-39800,60"));
	Set(Place, TEXT("ReturnValue"), TEXT("InSight"));
	Set(Place, TEXT("ScreenLocation"), TEXT("Pixel"));
	UEdGraphNode* Back = Ask(TEXT("MatchProjectWorldLocationToScreen"));
	Gaze.Say(Back, TEXT("WorldLocation"), TEXT("-2000,-41000,300"));
	Set(Back, TEXT("ReturnValue"), TEXT("Behind"));
	UEdGraphNode* Eye = Ask(TEXT("MatchGetPlayerViewPoint"));
	Set(Eye, TEXT("Location"), TEXT("Eye"));
	Set(Eye, TEXT("Rotation"), TEXT("Turned"));
	UEdGraphNode* Pointer = Ask(TEXT("MatchGetMousePosition"));
	Set(Pointer, TEXT("LocationX"), TEXT("X"));
	Set(Pointer, TEXT("LocationY"), TEXT("Y"));
	UEdGraphNode* Screen = Ask(TEXT("MatchGetViewportSize"));
	Set(Screen, TEXT("SizeX"), TEXT("Wide"));
	Set(Screen, TEXT("SizeY"), TEXT("Tall"));
	UEdGraphNode* Under = Ask(TEXT("MatchGetHitResultUnderCursor"));
	Set(Under, TEXT("ReturnValue"), TEXT("Hit"));
	UEdGraphNode* Break = Gaze.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
	Gaze.Wire(Under, TEXT("HitResult"), Break, TEXT("Hit"));
	Set(Break, TEXT("ImpactPoint"), TEXT("Met"));
	UEdGraphNode* Off = Ask(TEXT("MatchGetHitResultAtScreenPosition"));
	Gaze.Say(Off, TEXT("ScreenPosition"), TEXT("(X=1,Y=1)"));
	Gaze.Say(Off, TEXT("Channel"), TEXT("ECC_Camera"));
	Set(Off, TEXT("ReturnValue"), TEXT("HitCorner"));
	UEdGraphNode* Finger = Ask(TEXT("MatchGetInputTouchState"));
	Gaze.Say(Finger, TEXT("FingerIndex"), TEXT("Touch2"));
	Set(Finger, TEXT("LocationX"), TEXT("TouchX"));
	Set(Finger, TEXT("LocationY"), TEXT("TouchY"));
	Set(Finger, TEXT("bIsCurrentlyPressed"), TEXT("Touching"));
	UEdGraphNode* Pressed = Ask(TEXT("MatchGetHitResultUnderFinger"));
	Gaze.Say(Pressed, TEXT("FingerIndex"), TEXT("Touch2"));
	Set(Pressed, TEXT("ReturnValue"), TEXT("HitTouch"));
	Set(Gaze.Call(UPurrInputNodes::StaticClass(), TEXT("MatchGetControlRotation")), TEXT("ReturnValue"), TEXT("Control"));
	UEdGraphNode* Camera = Gaze.Call(UPurrInputNodes::StaticClass(), TEXT("MatchGetPlayerCamera"));
	Gaze.Wire(Gaze.Get(TEXT("OwnerId")), TEXT("OwnerId"), Camera, TEXT("Player"));
	UEdGraphNode* Parts = Gaze.Add<UK2Node_BreakStruct>([](UK2Node_BreakStruct* Node) { Node->StructType = FPlayerCamera::StaticStruct(); });
	Gaze.Wire(Camera, TEXT("ReturnValue"), Parts, TEXT("PlayerCamera"));
	Set(Parts, TEXT("Location"), TEXT("Seen"));
	Set(Parts, TEXT("Rotation"), TEXT("SeenTurned"));
	Set(Parts, TEXT("FOV"), TEXT("Fov"));
	Set(Parts, TEXT("bOrthographic"), TEXT("Flat"));
	UEdGraphNode* Tapped = Gaze.Call(UPurrInputNodes::StaticClass(), TEXT("MatchWasKeyJustPressed"));
	Gaze.Say(Tapped, TEXT("Key"), TEXT("Touch2"));
	UEdGraphNode* If = Gaze.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	Gaze.Wire(Tapped, TEXT("ReturnValue"), If, TEXT("Condition"));
	Gaze.Then(Last, If);
	UEdGraphNode* More = Gaze.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Gaze.Wire(Gaze.Get(TEXT("Taps")), TEXT("Taps"), More, TEXT("A"));
	Gaze.Say(More, TEXT("B"), TEXT("1"));
	Last = If;
	Set(More, TEXT("ReturnValue"), TEXT("Taps"));
	AActor* Gazer = World->SpawnActor<AActor>(Gaze.Compile());
	AActor* Wall = World->SpawnActor<AActor>(AThing::StaticClass()); // What the pointer is over
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Box->SetBoxExtent(FVector(20, 5000, 5000));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Box->SetCollisionObjectType(ECC_WorldStatic);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Wall->SetRootComponent(Box);
	Wall->AddInstanceComponent(Box);
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(1500, -39800, 0));

	FScreen Held(Game, World, FIntPoint(1600, 720)); // Wider than the camera, which has bars at its sides
	FMinimalViewInfo View;
	View.Location = FVector(100.25, -40000.5, 300);
	View.Rotation = FRotator(-20, 35, 10);
	View.FOV = 70;
	View.AspectRatio = 16 / 9.0f;
	View.bConstrainAspectRatio = true;
	View.OrthoWidth = 2000;
	View.OrthoNearClipPlane = 5;
	View.OrthoFarClipPlane = 10000;
	View.bAutoCalculateOrthoPlanes = false;
	Held.See(View);
	Held.Player->SetControlRotation(FRotator(-30, 200, 0));
	Held.Viewport->Pointer = FVector2D(1000, 250);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph that asks about the player's screen and camera builds"));
	Match->UseInputOf(Held.Player);
	auto Frames = [Match](int32 Count)
	{
		for (int32 Frame = 0; Frame < Count; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	};
	// The pointer's ray, a corner's, a place's pixel: Unreal's own on the same screen
	auto Same = [&](double Slack)
	{
		FVector From, Way, CornerFrom, CornerWay;
		FVector2D Pixel;
		const bool bAll = Held.Player->DeprojectMousePositionToWorld(From, Way) && Held.Player->DeprojectScreenPositionToWorld(160 + 20, 700, CornerFrom, CornerWay)
			&& Held.Player->ProjectWorldLocationToScreen(FVector(900, -39800, 60), Pixel, true);
		const FVector Here = Read<FVector>(Gazer, TEXT("From")), There = Read<FVector>(Gazer, TEXT("Way")), HereToo = Read<FVector>(Gazer, TEXT("CornerFrom")), ThereToo = Read<FVector>(Gazer, TEXT("CornerWay"));
		const FVector2D At = Read<FVector2D>(Gazer, TEXT("Pixel"));
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      from %s way %s, Unreal's %s %s"), *Here.ToString(), *There.ToString(), *From.ToString(), *Way.ToString());
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      from %s way %s, Unreal's %s %s"), *HereToo.ToString(), *ThereToo.ToString(), *CornerFrom.ToString(), *CornerWay.ToString());
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at %s, Unreal's %s"), *At.ToString(), *Pixel.ToString());
		return bAll && Read<bool>(Gazer, TEXT("Pointed")) && Here.Equals(From, Slack) && There.Equals(Way, 0.001) && HereToo.Equals(CornerFrom, Slack) && ThereToo.Equals(CornerWay, 0.001)
			&& Read<bool>(Gazer, TEXT("InSight")) && At.Equals(Pixel, 0.5);
	};
	Frames(10);
	Check(Same(0.1), TEXT("the pointer's way into the world and a place's pixel are Unreal's own, with bars beside the camera"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      eye %s turned %s, sees %s %s fov %f, control %s"), *Read<FVector>(Gazer, TEXT("Eye")).ToString(), *Read<FRotator>(Gazer, TEXT("Turned")).ToString(),
		*Read<FVector>(Gazer, TEXT("Seen")).ToString(), *Read<FRotator>(Gazer, TEXT("SeenTurned")).ToString(), Read<double>(Gazer, TEXT("Fov")), *Read<FRotator>(Gazer, TEXT("Control")).ToString());
	Check(Read<FVector>(Gazer, TEXT("Eye")).Equals(View.Location, 0.01) && Read<FRotator>(Gazer, TEXT("Turned")).Equals(View.Rotation, 0.01), TEXT("its camera is where it is, turned as it is"));
	Check(Read<FVector>(Gazer, TEXT("Seen")).Equals(View.Location, 0.01) && Read<FRotator>(Gazer, TEXT("SeenTurned")).Equals(View.Rotation, 0.01) && FMath::IsNearlyEqual(Read<double>(Gazer, TEXT("Fov")), 70.0, 0.05)
		&& !Read<bool>(Gazer, TEXT("Flat")), TEXT("and so for any player, with its field of view"));
	Check(Read<FRotator>(Gazer, TEXT("Control")).Equals(FRotator(-30, 200, 0), 0.01) || Read<FRotator>(Gazer, TEXT("Control")).Equals(FRotator(-30, -160, 0), 0.01), TEXT("and the Player Controller's own rotation"));
	Check(Read<int32>(Gazer, TEXT("Wide")) == 1280 && Read<int32>(Gazer, TEXT("Tall")) == 720 && Read<double>(Gazer, TEXT("X")) == 840 && Read<double>(Gazer, TEXT("Y")) == 250 && !Read<bool>(Gazer, TEXT("Behind")),
		TEXT("the screen is what the camera fills, and what's behind it has no pixel"));
	auto Touch = [&](ETouchType::Type How)
	{
		SayTouch(*Held.Player->PlayerInput, ETouchIndex::Touch2, How, FVector2D(1000, 250), How == ETouchType::Ended ? 0.0f : 1.0f);
		Held.Player->PlayerInput->ProcessInputStack({}, 1.0f / 60.0f, false);
		Frames(10);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a finger at %.0f %.0f, down %d, over something %d, tapped %d"), Read<double>(Gazer, TEXT("TouchX")), Read<double>(Gazer, TEXT("TouchY")), Read<bool>(Gazer, TEXT("Touching")), Read<bool>(Gazer, TEXT("HitTouch")), Read<int32>(Gazer, TEXT("Taps")));
		return Read<double>(Gazer, TEXT("TouchX")) == 840 && Read<double>(Gazer, TEXT("TouchY")) == 250 && Read<int32>(Gazer, TEXT("Taps")) == 1;
	};
	Check(!Read<bool>(Gazer, TEXT("Touching")) && !Read<int32>(Gazer, TEXT("Taps")) && Touch(ETouchType::Began) && Read<bool>(Gazer, TEXT("Touching")) && Read<bool>(Gazer, TEXT("HitTouch")), TEXT("a finger on the screen is where it is, pressed once, and over what the match has there"));
	Check(Touch(ETouchType::Ended) && !Read<bool>(Gazer, TEXT("Touching")) && !Read<bool>(Gazer, TEXT("HitTouch")), TEXT("and is let go of where it was"));
	const FVector From = Read<FVector>(Gazer, TEXT("From")), Way = Read<FVector>(Gazer, TEXT("Way")), Met = Read<FVector>(Gazer, TEXT("Met"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      met %s"), *Met.ToString());
	Check(Read<bool>(Gazer, TEXT("Hit")) && Met.Equals(From + Way * ((1480 - From.X) / Way.X), 1) && !Read<bool>(Gazer, TEXT("HitCorner")), TEXT("what's under the pointer is met, by its channel"));

	Held.Viewport->Pointer = FVector2D(-1, -1);
	View.ProjectionMode = ECameraProjectionMode::Orthographic;
	View.bConstrainAspectRatio = false;
	Held.See(View);
	Frames(10);
	Check(!Read<bool>(Gazer, TEXT("Pointed")) && !Read<bool>(Gazer, TEXT("Hit")) && Read<int32>(Gazer, TEXT("Wide")) == 1600, TEXT("a pointer off the game points at nothing"));
	Held.Viewport->Pointer = FVector2D(1000, 250);
	Frames(10);
	FVector Flat, Along, Corner20, CornerAlong;
	FVector2D Pixel;
	const bool bFlat = Held.Player->DeprojectMousePositionToWorld(Flat, Along) && Held.Player->DeprojectScreenPositionToWorld(20, 700, Corner20, CornerAlong) && Held.Player->ProjectWorldLocationToScreen(FVector(900, -39800, 60), Pixel);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      from %s way %s, Unreal's %s %s"), *Read<FVector>(Gazer, TEXT("From")).ToString(), *Read<FVector>(Gazer, TEXT("Way")).ToString(), *Flat.ToString(), *Along.ToString());
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      from %s, Unreal's %s, at %s, Unreal's %s"), *Read<FVector>(Gazer, TEXT("CornerFrom")).ToString(), *Corner20.ToString(), *Read<FVector2D>(Gazer, TEXT("Pixel")).ToString(), *Pixel.ToString());
	Check(bFlat && Read<bool>(Gazer, TEXT("Flat")) && Read<FVector>(Gazer, TEXT("From")).Equals(Flat, 0.2) && Read<FVector>(Gazer, TEXT("Way")).Equals(Along, 0.001) && Read<FVector>(Gazer, TEXT("CornerFrom")).Equals(Corner20, 0.2)
		&& Read<FVector2D>(Gazer, TEXT("Pixel")).Equals(Pixel, 0.5), TEXT("and an orthographic camera's are Unreal's too"));
	Match->Stop();
	Match->UseInputOf(nullptr);
	Gazer->Destroy();
	Wall->Destroy();
}

// Each trace node there is a shape for, along a line of what answers it differently by its own collision settings
static void CheckTraces(UPurrMatch* Match, UWorld* World)
{
	TArray<AActor*> Made;
	auto Stand = [&](double X, ECollisionChannel Kind, ECollisionEnabled::Type Enabled, ECollisionResponse All, UClass* Class)
	{
		AActor* One = World->SpawnActor<AActor>(Class);
		UBoxComponent* Box = NewObject<UBoxComponent>(One);
		Box->SetBoxExtent(FVector(50, 50, 100));
		Box->SetCollisionEnabled(Enabled);
		Box->SetCollisionObjectType(Kind);
		Box->SetCollisionResponseToAllChannels(All);
		Box->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore);
		One->SetRootComponent(Box);
		One->AddInstanceComponent(Box);
		Box->RegisterComponent();
		One->SetActorLocation(FVector(X, -30000, 0)); // Away from what the checks before it left
		Made.Add(One);
		return Box;
	};
	Stand(200, ECC_WorldDynamic, ECollisionEnabled::QueryOnly, ECR_Overlap, AThing::StaticClass());
	Stand(400, ECC_WorldStatic, ECollisionEnabled::QueryAndPhysics, ECR_Block, AThing::StaticClass())->SetCollisionResponseToChannel(ECC_Visibility, ECR_Overlap);
	Stand(800, ECC_Pawn, ECollisionEnabled::QueryAndPhysics, ECR_Block, AThing::StaticClass())->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	UBoxComponent* Glass = Stand(1100, ECC_WorldStatic, ECollisionEnabled::QueryOnly, ECR_Ignore, AActor::StaticClass()); // Scenery only a trace meets
	Glass->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
	Stand(1400, ECC_GameTraceChannel1, ECollisionEnabled::QueryAndPhysics, ECR_Block, AThing::StaticClass());
	// Along another line, what the channel of a kind of object is asked of: Physics Only, Query Only for Vehicles, and scenery's for Pawns
	UBoxComponent* Hollow = Stand(200, ECC_WorldStatic, ECollisionEnabled::PhysicsOnly, ECR_Block, AThing::StaticClass());
	UBoxComponent* Gate = Stand(400, ECC_WorldStatic, ECollisionEnabled::QueryOnly, ECR_Ignore, AThing::StaticClass());
	Gate->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	UBoxComponent* Screen = Stand(600, ECC_WorldStatic, ECollisionEnabled::QueryOnly, ECR_Ignore, AActor::StaticClass());
	Screen->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	for (UBoxComponent* One : { Hollow, Gate, Screen })
	{
		One->GetOwner()->AddActorWorldOffset(FVector(0, -1000, 0));
	}

	FDrawing Sight(TEXT("BP_Sight"), ASimulatedActor::StaticClass());
	for (const TCHAR* Name : { TEXT("Lines"), TEXT("Boxes"), TEXT("Near") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Sight.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	for (const TCHAR* Name : { TEXT("Pill"), TEXT("Ball"), TEXT("Heard"), TEXT("Behind"), TEXT("Pawns"), TEXT("Cars") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Sight.Blueprint, Name, FDrawing::Type(S::PC_Real));
	}
	FBlueprintEditorUtils::AddMemberVariable(Sight.Blueprint, TEXT("Blocked"), FDrawing::Type(S::PC_Boolean));
	Sight.Compile();
	UEdGraphNode* Last = Sight.Event(TEXT("SimulatedTick"));
	auto Trace = [&](FName Name)
	{
		UEdGraphNode* Node = Sight.Call(UPurrMatchNodes::StaticClass(), Name);
		if (Node->FindPin(TEXT("End")))
		{
			Sight.Say(Node, TEXT("Start"), TEXT("0,-30000,0"));
			Sight.Say(Node, TEXT("End"), TEXT("2000,-30000,0"));
		}
		Sight.Then(Last, Node);
		return Last = Node;
	};
	auto Kinds = [&](UEdGraphNode* Of, TArray<const TCHAR*> All)
	{
		UK2Node_MakeArray* Array = Sight.Add<UK2Node_MakeArray>([](UK2Node_MakeArray*) {});
		Sight.Wire(Array, TEXT("Array"), Of, TEXT("ObjectTypes"));
		for (int32 i = 0; i < All.Num(); i++)
		{
			if (i)
			{
				Array->AddInputPin();
			}
			Sight.Say(Array, *FString::Printf(TEXT("[%d]"), i), All[i]);
		}
	};
	auto Set = [&](UEdGraphNode* From, const TCHAR* Out, const TCHAR* Name)
	{
		UEdGraphNode* Node = Sight.Set(Name);
		Sight.Wire(From, Out, Node, Name);
		Sight.Then(Last, Node);
		Last = Node;
	};
	auto Count = [&](UEdGraphNode* From, const TCHAR* Out, const TCHAR* Name)
	{
		UEdGraphNode* Length = Sight.Array(TEXT("Array_Length"));
		Sight.Wire(From, Out, Length, TEXT("TargetArray"));
		Set(Length, TEXT("ReturnValue"), Name);
	};
	auto Far = [&](UEdGraphNode* From, const TCHAR* Name)
	{
		UEdGraphNode* Break = Sight.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
		Sight.Wire(From, TEXT("Hit"), Break, TEXT("Hit"));
		Set(Break, TEXT("Distance"), Name);
	};
	UEdGraphNode* Lines = Trace(TEXT("MatchLineTraceMulti"));
	Set(Lines, TEXT("ReturnValue"), TEXT("Blocked"));
	Count(Lines, TEXT("Hits"), TEXT("Lines"));
	UEdGraphNode* Boxes = Trace(TEXT("MatchBoxTraceMultiForObjects"));
	Sight.Say(Boxes, TEXT("HalfSize"), TEXT("20,20,20"));
	Sight.Say(Boxes, TEXT("Orientation"), TEXT("0,45,0"));
	Kinds(Boxes, { TEXT("ObjectTypeQuery2"), TEXT("ObjectTypeQuery3"), TEXT("ObjectTypeQuery7") }); // WorldDynamic, Pawn and Projectile
	Count(Boxes, TEXT("Hits"), TEXT("Boxes"));
	UEdGraphNode* Pill = Trace(TEXT("MatchCapsuleTraceForObjects"));
	Sight.Say(Pill, TEXT("Radius"), TEXT("30"));
	Sight.Say(Pill, TEXT("HalfHeight"), TEXT("80"));
	Kinds(Pill, { TEXT("ObjectTypeQuery7") });
	Far(Pill, TEXT("Pill"));
	UEdGraphNode* Ball = Trace(TEXT("MatchSphereTrace"));
	Sight.Say(Ball, TEXT("Start"), TEXT("500,-30000,0"));
	Sight.Say(Ball, TEXT("Radius"), TEXT("30"));
	Sight.Say(Ball, TEXT("Channel"), TEXT("ECC_Camera"));
	Far(Ball, TEXT("Ball"));
	UEdGraphNode* Heard = Trace(TEXT("MatchLineTrace"));
	Sight.Say(Heard, TEXT("Channel"), TEXT("ECC_GameTraceChannel2"));
	Far(Heard, TEXT("Heard"));
	UEdGraphNode* Near = Trace(TEXT("MatchCapsuleOverlapActors"));
	Sight.Say(Near, TEXT("Location"), TEXT("800,-30000,160"));
	Sight.Say(Near, TEXT("Radius"), TEXT("30"));
	Sight.Say(Near, TEXT("HalfHeight"), TEXT("80"));
	Sight.Choose(Near, TEXT("Class"), AThing::StaticClass());
	Count(Near, TEXT("Found"), TEXT("Near"));
	UEdGraphNode* Behind = Trace(TEXT("MatchLineTrace"));
	Sight.Wire(Near, TEXT("Found"), Behind, TEXT("ActorsToIgnore"));
	Far(Behind, TEXT("Behind"));
	for (const TCHAR* Name : { TEXT("Pawns"), TEXT("Cars") })
	{
		UEdGraphNode* Of = Trace(TEXT("MatchLineTrace"));
		Sight.Say(Of, TEXT("Start"), TEXT("0,-31000,0"));
		Sight.Say(Of, TEXT("End"), TEXT("2000,-31000,0"));
		Sight.Say(Of, TEXT("Channel"), Name[0] == TEXT('P') ? TEXT("ECC_Pawn") : TEXT("ECC_Vehicle"));
		Far(Of, Name);
	}
	AActor* Eye = World->SpawnActor<AActor>(Sight.Compile());
	Made.Add(Eye);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph with each kind of trace builds"));
	for (int32 Frame = 0; Frame < 20; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      lines %d blocked %d boxes %d pill %f ball %f heard %f near %d behind %f"), Read<int32>(Eye, TEXT("Lines")), Read<bool>(Eye, TEXT("Blocked")), Read<int32>(Eye, TEXT("Boxes")),
		Read<double>(Eye, TEXT("Pill")), Read<double>(Eye, TEXT("Ball")), Read<double>(Eye, TEXT("Heard")), Read<int32>(Eye, TEXT("Near")), Read<double>(Eye, TEXT("Behind")));
	Check(Read<int32>(Eye, TEXT("Lines")) == 3 && Read<bool>(Eye, TEXT("Blocked")), TEXT("a Multi trace has what it overlaps on the way to what blocks it"));
	Check(Read<int32>(Eye, TEXT("Boxes")) == 3 && FMath::IsNearlyEqual(Read<double>(Eye, TEXT("Pill")), 1320.0, 1.0), TEXT("one for objects meets those kinds alone, the project's own too"));
	Check(FMath::IsNearlyEqual(Read<double>(Eye, TEXT("Ball")), 820.0, 1.0), TEXT("one on a channel goes through what ignores it"));
	Check(FMath::IsNearlyEqual(Read<double>(Eye, TEXT("Heard")), 1050.0, 0.5), TEXT("and meets scenery that's there for that trace alone"));
	Check(Read<int32>(Eye, TEXT("Near")) == 1, TEXT("a capsule finds whose collision it meets"));
	Check(FMath::IsNearlyEqual(Read<double>(Eye, TEXT("Behind")), 1350.0, 0.5), TEXT("and a line passes by the Actors it found"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      on Pawn %f, on Vehicle %f"), Read<double>(Eye, TEXT("Pawns")), Read<double>(Eye, TEXT("Cars")));
	Check(FMath::IsNearlyEqual(Read<double>(Eye, TEXT("Pawns")), 550.0, 0.5) && FMath::IsNearlyEqual(Read<double>(Eye, TEXT("Cars")), 350.0, 0.5),
		TEXT("one on a kind of object's channel meets what is Query Only and blocks it, and nothing that is Physics Only"));
	Match->Stop();
	Sight.Pin(Pill, TEXT("ObjectTypes"), EGPD_Input)->BreakAllPinLinks();
	Sight.Compile();
	Check(!FPurrBuild::Build(World) && Pill->bHasCompilerMessage && Pill->ErrorMsg.Contains(TEXT("Wire a Make Array to Object Types")), TEXT("one with no kinds of object says on the node what to wire"));
	Kinds(Pill, { TEXT("ObjectTypeQuery7") });
	Sight.Compile();
	for (AActor* One : Made)
	{
		One->Destroy();
	}
}

// A shot at where a runner was as the player saw it hits after one at where it is, by the ticks they see it behind
static void CheckRewind(UPurrMatch* Match, UWorld* World)
{
	ARunner* Runner = World->SpawnActor<ARunner>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Runner);
	Box->SetBoxExtent(FVector(50, 60, 50)); // Of the 100 it goes a tick
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Runner->SetRootComponent(Box);
	Runner->AddInstanceComponent(Box);
	Box->RegisterComponent();
	UPurrBodyComponent* Body = NewObject<UPurrBodyComponent>(Runner);
	Body->Type = EPurrBodyType::Kinematic;
	Body->bRewind = true;
	Runner->AddInstanceComponent(Body);
	Body->RegisterComponent();
	Runner->SetActorLocation(FVector(1000, -60000, 0));

	FDrawing Shot(TEXT("BP_Shot"), ASimulatedActor::StaticClass());
	for (const TCHAR* Name : { TEXT("Steps"), TEXT("Here"), TEXT("Seen"), TEXT("Near") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Shot.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	Shot.Compile();
	UEdGraphNode* Joined = Shot.Event(TEXT("OnPlayerJoined"));
	UEdGraphNode* Give = Shot.Call(ASimulatedActor::StaticClass(), TEXT("GiveOwnership"));
	Shot.Wire(Joined, TEXT("Player"), Give, TEXT("Player"));
	Shot.Then(Joined, Give);
	UEdGraphNode* Each = Shot.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
	CastChecked<UK2Node_ExecutionSequence>(Each)->AddInputPin();
	CastChecked<UK2Node_ExecutionSequence>(Each)->AddInputPin();
	Shot.Then(Shot.Event(TEXT("SimulatedTickWithOwner")), Each);
	UEdGraphNode* More = Shot.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Shot.Wire(Shot.Get(TEXT("Steps")), TEXT("Steps"), More, TEXT("A"));
	Shot.Say(More, TEXT("B"), TEXT("1"));
	UEdGraphNode* Step = Shot.Set(TEXT("Steps"));
	Shot.Wire(More, TEXT("ReturnValue"), Step, TEXT("Steps"));
	Shot.Then(Each, Step, TEXT("then_0"));
	auto Ask = [&](FName Name, const TCHAR* Into)
	{
		UEdGraphNode* Node = Shot.Call(UPurrMatchNodes::StaticClass(), Name);
		UEdGraphNode* If = Shot.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		Shot.Wire(Node, TEXT("ReturnValue"), If, TEXT("Condition"));
		Shot.Then(Node, If);
		UEdGraphNode* Set = Shot.Set(Into);
		Shot.Wire(Shot.Get(TEXT("Steps")), TEXT("Steps"), Set, Into);
		Shot.Then(If, Set);
		return Node;
	};
	UEdGraphNode* Here = Ask(TEXT("MatchLineTrace"), TEXT("Here"));
	UEdGraphNode* Seen = Ask(TEXT("MatchLineTrace"), TEXT("Seen"));
	UEdGraphNode* Near = Ask(TEXT("MatchSphereOverlapActors"), TEXT("Near"));
	UEdGraphNode* Rewind = Shot.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchRewind"));
	for (UEdGraphNode* One : { Here, Seen })
	{
		Shot.Say(One, TEXT("Start"), TEXT("0,-57000,0"));
		Shot.Say(One, TEXT("End"), TEXT("2000,-57000,0"));
	}
	Shot.Say(Near, TEXT("Location"), TEXT("1000,-57000,0"));
	Shot.Say(Near, TEXT("Radius"), TEXT("5"));
	Shot.Choose(Near, TEXT("Class"), ARunner::StaticClass());
	Shot.Wire(Rewind, TEXT("Past"), Seen, TEXT("Past"));
	Shot.Wire(Rewind, TEXT("Past"), Near, TEXT("Past"));
	Shot.Then(Each, Here, TEXT("then_1"));
	Shot.Then(Each, Rewind, TEXT("then_2"));
	Shot.Then(Rewind, Seen);
	Shot.Then(Each, Near, TEXT("then_3"));
	AActor* Shooter = World->SpawnActor<AActor>(Shot.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph that shoots at the past builds"));
	for (int32 Frame = 0; Frame < 80; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	const int32 Now = Read<int32>(Shooter, TEXT("Here")), Past = Read<int32>(Shooter, TEXT("Seen")), Also = Read<int32>(Shooter, TEXT("Near"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d steps: hit as it is at %d, as it was seen at %d, near then at %d"), Read<int32>(Shooter, TEXT("Steps")), Now, Past, Also);
	Check(Now > 0 && Past > Now && Past <= Now + 5, TEXT("a trace of the past meets a runner where the player saw it"));
	Check(Also > Now && Also <= Now + 5, TEXT("and so does an overlap"));
	Match->Stop();
	Body->bRewind = false;
	FPurrBuild::LevelText(World, { TEXT("physics"), TEXT("rewinds") }); // Which says that nothing keeps its past
	float& Keeps = GetMutableDefault<UPurrSettings>()->MaxRewind;
	const float Kept = Keeps;
	Keeps = 0;
	Check(!FPurrBuild::Build(World) && Rewind->bHasCompilerMessage && Rewind->ErrorMsg.Contains(TEXT("Max Rewind is 0")), TEXT("with a Max Rewind of 0 Match Rewind says what to set"));
	Keeps = Kept;
	Shooter->Destroy();
	Runner->Destroy();
}

// Every visibility node, and the events of what this machine is shown. What a hidden one does on another's machine is
// PurrSecretsTest.cpp's
static void CheckVisibility(UPurrMatch* Match, UWorld* World)
{
	FDrawing Spy(TEXT("BP_Spy"), ASafe::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Spy.Blueprint, TEXT("Team"), FDrawing::Type(S::PC_Struct, FAudience::StaticStruct()));
	FBlueprintEditorUtils::AddMemberVariable(Spy.Blueprint, TEXT("Clues"), FDrawing::Type(S::PC_Struct, FVisibilityGroup::StaticStruct()));
	for (const TCHAR* Name : { TEXT("Mine"), TEXT("Has") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Spy.Blueprint, Name, FDrawing::Type(S::PC_Boolean));
	}
	FBlueprintEditorUtils::AddMemberVariable(Spy.Blueprint, TEXT("Came"), FDrawing::Type(S::PC_Int));
	Spy.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Spy.Blueprint, TEXT("Came"))].PropertyFlags |= CPF_Transient;
	Spy.Compile();
	UClass* Nodes = UPurrMatchNodes::StaticClass();
	UEdGraphNode* Joined = Spy.Event(TEXT("OnPlayerJoined"));
	UEdGraphNode* Last = Joined;
	auto Do = [&](FName Name)
	{
		UEdGraphNode* Node = Spy.Call(Nodes, Name);
		Spy.Then(Last, Node);
		return Last = Node;
	};
	auto Give = [&](UEdGraphNode* From, const TCHAR* Out, UEdGraphNode* To, const TCHAR* In) { Spy.Wire(From, Out, To, In); return From; };
	auto Keep = [&](UEdGraphNode* From, const TCHAR* Out, const TCHAR* Name)
	{
		UEdGraphNode* Node = Spy.Set(Name);
		Spy.Wire(From, Out, Node, Name);
		Spy.Then(Last, Node);
		Last = Node;
	};
	auto Owner = [&](UEdGraphNode* To) { Give(Joined, TEXT("Player"), To, TEXT("Player")); };
	UEdGraphNode* Only = Spy.Call(Nodes, TEXT("AudienceOnly"));
	Owner(Only);
	UEdGraphNode* Purse = Do(TEXT("MatchSetComponentVisibility"));
	Spy.Choose(Purse, TEXT("ComponentClass"), UPurse::StaticClass());
	Give(Only, TEXT("ReturnValue"), Purse, TEXT("Audience"));
	Keep(Spy.Call(Nodes, TEXT("AudienceNone")), TEXT("ReturnValue"), TEXT("Team"));
	UEdGraphNode* Adds = Do(TEXT("AudienceAdd"));
	Give(Spy.Get(TEXT("Team")), TEXT("Team"), Adds, TEXT("Audience"));
	Owner(Adds);
	UEdGraphNode* Has = Spy.Call(Nodes, TEXT("AudienceContains"));
	Give(Spy.Get(TEXT("Team")), TEXT("Team"), Has, TEXT("Audience"));
	Owner(Has);
	Keep(Has, TEXT("ReturnValue"), TEXT("Mine"));
	UEdGraphNode* Makes = Do(TEXT("MatchCreateVisibilityGroup"));
	Give(Spy.Get(TEXT("Team")), TEXT("Team"), Makes, TEXT("Audience"));
	Keep(Makes, TEXT("ReturnValue"), TEXT("Clues"));
	auto Clues = [&](UEdGraphNode* To) { Give(Spy.Get(TEXT("Clues")), TEXT("Clues"), To, TEXT("Group")); };
	Clues(Do(TEXT("MatchSetVisibilityGroup")));
	UEdGraphNode* Again = Do(TEXT("MatchResetComponentVisibility"));
	Spy.Choose(Again, TEXT("ComponentClass"), UPurse::StaticClass());
	UEdGraphNode* Grouped = Do(TEXT("MatchSetComponentVisibilityGroup"));
	Spy.Choose(Grouped, TEXT("ComponentClass"), UPurse::StaticClass());
	Clues(Grouped);
	UEdGraphNode* Everyone = Do(TEXT("MatchSetGroupAudience"));
	Clues(Everyone);
	Give(Spy.Call(Nodes, TEXT("AudienceAll")), TEXT("ReturnValue"), Everyone, TEXT("Audience"));
	UEdGraphNode* Part = Spy.Call(ASimulatedActor::StaticClass(), TEXT("K2_TryGetComponent"));
	Spy.Choose(Part, TEXT("ComponentClass"), UPurse::StaticClass());
	UEdGraphNode* Valid = Spy.Call(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
	Spy.Wire(Part, TEXT("ReturnValue"), Valid, TEXT("Object"));
	Keep(Valid, TEXT("ReturnValue"), TEXT("Has"));
	UEdGraphNode* Shown = Spy.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node) { Node->Hears = EMatchHeard::Shown; Node->bLocal = true; });
	UEdGraphNode* More = Spy.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Spy.Wire(Spy.Get(TEXT("Came")), TEXT("Came"), More, TEXT("A"));
	Spy.Say(More, TEXT("B"), TEXT("1"));
	UEdGraphNode* Came = Spy.Set(TEXT("Came"));
	Spy.Wire(More, TEXT("ReturnValue"), Came, TEXT("Came"));
	Spy.Then(Shown, Came);
	ASafe* Actor = Cast<ASafe>(World->SpawnActor<AActor>(Spy.Compile()));
	Check(Actor && FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph with the visibility nodes builds"));
	for (int32 Frame = 0; Frame < 20; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      mine %d has %d shows %d came %d shown %d"), Read<bool>(Actor, TEXT("Mine")), Read<bool>(Actor, TEXT("Has")), !!Actor->TryGetComponent<UPurse>(), Read<int32>(Actor, TEXT("Came")), Actor->Shows);
	Check(Read<bool>(Actor, TEXT("Mine")) && Read<bool>(Actor, TEXT("Has")) && Actor->TryGetComponent<UPurse>(), TEXT("an audience has who was added, and the match has every component"));
	Check(Read<int32>(Actor, TEXT("Came")) == 1 && Actor->Shows == 1, TEXT("On Shown (Local) hears it come, once, and so does C++"));
	Match->Stop();
	Spy.Choose(Purse, TEXT("ComponentClass"), nullptr);
	Spy.Compile();
	Check(!FPurrBuild::Build(World) && Purse->bHasCompilerMessage && Purse->ErrorMsg.Contains(TEXT("Choose the simulated component's class")), TEXT("with no class chosen, the node says so"));
	Spy.Choose(Purse, TEXT("ComponentClass"), UPurse::StaticClass());
	Spy.Compile();
	Actor->Destroy();
}

// The Open Level nodes in a simulated graph are the match's, as simulated C++'s OpenLevel is:
// the build writes each as that OpenLevel, which makes the level it names one of the match's, or says on the node what to choose
static void CheckOpenLevel(UWorld* World)
{
	// What the build wrote of the Blueprint (the project's own ADoor opens Entry too, so game.fields can't tell)
	auto Opens = [](const TCHAR* Line)
	{
		TArray<FString> Found;
		const FString Folder = FPaths::ProjectIntermediateDir() / TEXT("PurrBlueprints");
		IFileManager::Get().FindFiles(Found, *(Folder / TEXT("BP_Exit_*.h")), true, false);
		FString Text;
		return Found.Num() == 1 && FFileHelper::LoadFileToString(Text, *(Folder / Found[0])) && Text.Contains(Line);
	};
	FDrawing Exit(TEXT("BP_Exit"), ASimulatedActor::StaticClass());
	UEdGraphNode* Tick = Exit.Event(TEXT("SimulatedTick"));
	UEdGraphNode* Open = Exit.Call(UGameplayStatics::StaticClass(), TEXT("OpenLevel"));
	Exit.Then(Tick, Open);
	ASimulatedActor* Placed = World->SpawnActor<ASimulatedActor>(Exit.Compile(), FTransform::Identity);
	Check(!FPurrBuild::Build(World) && Open->bHasCompilerMessage && Open->ErrorMsg.Contains(TEXT("Type the level's name")), TEXT("Open Level with no level says on the node what to type"));
	Exit.Pin(Open, TEXT("LevelName"), EGPD_Input)->DefaultValue = TEXT("/Engine/Maps/Entry");
	Exit.Compile();
	Check(FPurrBuild::Build(World) && !Open->bHasCompilerMessage && Opens(TEXT("UGameplayStatics::OpenLevel(this, TEXT(\"/Engine/Maps/Entry\"));")), TEXT("Open Level (by Name) makes the level it names one of the match's"));
	// The one it's in, again: Get Current Level Name, run before it, through the String to Name the editor puts between them
	UEdGraphNode* Current = Exit.Call(UGameplayStatics::StaticClass(), TEXT("GetCurrentLevelName"));
	UEdGraphNode* Named = Exit.Call(UKismetStringLibrary::StaticClass(), TEXT("Conv_StringToName"));
	Exit.Then(Tick, Current);
	Exit.Then(Current, Open);
	Exit.Wire(Current, TEXT("ReturnValue"), Named, TEXT("InString"));
	Exit.Wire(Named, TEXT("ReturnValue"), Open, TEXT("LevelName"));
	// ...and read by the graph too, which is given the match's
	FBlueprintEditorUtils::AddMemberVariable(Exit.Blueprint, TEXT("Where"), FDrawing::Type(S::PC_String));
	Exit.Compile();
	UEdGraphNode* Where = Exit.Set(TEXT("Where"));
	Exit.Wire(Current, TEXT("ReturnValue"), Where, TEXT("Where"));
	Exit.Then(Open, Where);
	Exit.Compile();
	Check(FPurrBuild::Build(World) && !Open->bHasCompilerMessage && !Current->bHasCompilerMessage && Opens(TEXT("UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));"))
		&& !Opens(TEXT("/Engine/Maps/Entry")), TEXT("and wired to Get Current Level Name it opens the one it's in, no other"));
	Check(Opens(TEXT(" = UGameplayStatics::GetCurrentLevelName(this);")), TEXT("and Get Current Level Name reads the match's"));
	Where->DestroyNode();
	// By Object Reference: the level chosen in its Level
	Open->DestroyNode();
	Named->DestroyNode();
	Current->DestroyNode();
	UEdGraphNode* Soft = Exit.Call(UGameplayStatics::StaticClass(), TEXT("OpenLevelBySoftObjectPtr"));
	Exit.Then(Tick, Soft);
	Exit.Pin(Soft, TEXT("Level"), EGPD_Input)->DefaultValue = TEXT("/Engine/Maps/Entry.Entry");
	Exit.Compile();
	Check(FPurrBuild::Build(World) && !Soft->bHasCompilerMessage && Opens(TEXT("UGameplayStatics::OpenLevel(this, TEXT(\"/Engine/Maps/Entry\"));")),TEXT("Open Level (by Object Reference) makes the level chosen one of the match's"));
	// Match Keep, of the Blueprint's own Actor with nothing wired to it
	UEdGraphNode* Keep = Exit.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchKeep"));
	Exit.Then(Exit.Event(TEXT("OnSpawned")), Keep);
	Exit.Compile();
	Check(FPurrBuild::Build(World) && !Keep->bHasCompilerMessage && Opens(TEXT("Match::Keep(this);")), TEXT("Match Keep keeps the Blueprint's own Actor in the match when a level opens"));
	// Nothing of it in the builds after this one
	Keep->DestroyNode();
	Soft->DestroyNode();
	Exit.Compile();
	Placed->Destroy();
}

// Load and Unload Stream Level: what's wired to one runs once the match has the level's Actors, or has let them go
static void CheckStreams(UPurrMatch* Match, UWorld* World)
{
	FDrawing Loader(TEXT("BP_Loader"), ASimulatedActor::StaticClass());
	for (const TCHAR* Name : { TEXT("Soon"), TEXT("Came"), TEXT("Here"), TEXT("Gone"), TEXT("Still") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Loader.Blueprint, Name, FDrawing::Type(S::PC_Int), TEXT("0"));
	}
	FBlueprintEditorUtils::AddMemberVariable(Loader.Blueprint, TEXT("Had"), FDrawing::Type(S::PC_Boolean));
	FBlueprintEditorUtils::AddMemberVariable(Loader.Blueprint, TEXT("Has"), FDrawing::Type(S::PC_Boolean), TEXT("true"));
	Loader.Compile();
	auto Asked = [&](const TCHAR* Name) // Name = Get Streaming Level (Rooms), Is Level Loaded
	{
		UEdGraphNode* Level = Loader.Call(UGameplayStatics::StaticClass(), TEXT("GetStreamingLevel"));
		Loader.Pin(Level, TEXT("PackageName"), EGPD_Input)->DefaultValue = TEXT("Rooms");
		UEdGraphNode* Is = Loader.Call(ULevelStreaming::StaticClass(), TEXT("IsLevelLoaded"));
		Loader.Wire(Level, TEXT("ReturnValue"), Is, *S::PN_Self.ToString());
		UEdGraphNode* Set = Loader.Set(Name);
		Loader.Wire(Is, TEXT("ReturnValue"), Set, Name);
		return Set;
	};
	UEdGraphNode* Tick = Loader.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchTick"));
	auto Now = [&](const TCHAR* Name) // Name = Match Tick
	{
		UEdGraphNode* Set = Loader.Set(Name);
		Loader.Wire(Tick, TEXT("ReturnValue"), Set, Name);
		return Set;
	};
	auto Count = [&](const TCHAR* Name) // Name = how many Actors of the streamed level's class the match has
	{
		UEdGraphNode* All = Loader.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchFindAll"));
		FDrawing::Choose(All, TEXT("Class"), AStreamed::StaticClass());
		UEdGraphNode* Each = Loader.Macro(TEXT("ForEachLoop"));
		Loader.Wire(All, TEXT("ReturnValue"), Each, TEXT("Array"));
		UEdGraphNode* Plus = Loader.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Loader.Wire(Loader.Get(Name), Name, Plus, TEXT("A"));
		Loader.Say(Plus, TEXT("B"), TEXT("1"));
		UEdGraphNode* Set = Loader.Set(Name);
		Loader.Wire(Plus, TEXT("ReturnValue"), Set, Name);
		Loader.Then(Each, Set, TEXT("LoopBody"));
		return Each;
	};
	UEdGraphNode* Steps = Loader.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
	UEdGraphNode* Load = Loader.Call(UGameplayStatics::StaticClass(), TEXT("LoadStreamLevel"));
	Loader.Then(Loader.Event(TEXT("OnSpawned")), Steps);
	Loader.Then(Steps, Load, TEXT("then_0"));
	Loader.Then(Steps, Now(TEXT("Soon")), TEXT("then_1"));
	UEdGraphNode* Came = Now(TEXT("Came"));
	UEdGraphNode* Here = Count(TEXT("Here"));
	UEdGraphNode* Unload = Loader.Call(UGameplayStatics::StaticClass(), TEXT("UnloadStreamLevelBySoftObjectPtr"));
	Loader.Pin(Unload, TEXT("Level"), EGPD_Input)->DefaultValue = TEXT("/Game/PurrLevels/Rooms.Rooms");
	UEdGraphNode* Gone = Now(TEXT("Gone"));
	UEdGraphNode* Had = Asked(TEXT("Had"));
	UEdGraphNode* Has = Asked(TEXT("Has"));
	Loader.Then(Load, Came);
	Loader.Then(Came, Had);
	Loader.Then(Had, Here, TEXT("then"), TEXT("Exec"));
	Loader.Then(Here, Unload, TEXT("Completed"));
	Loader.Then(Unload, Gone);
	Loader.Then(Gone, Has);
	Loader.Then(Has, Count(TEXT("Still")), TEXT("then"), TEXT("Exec"));
	AActor* Actor = World->SpawnActor<AActor>(Loader.Compile());
	Check(!FPurrBuild::Build(World) && Load->bHasCompilerMessage && Load->ErrorMsg.Contains(TEXT("Type the level's name")), TEXT("Load Stream Level with no level says on the node what to type"));
	Actor->Destroy();
	Loader.Pin(Load, TEXT("LevelName"), EGPD_Input)->DefaultValue = TEXT("/Game/PurrLevels/Rooms");
	Actor = World->SpawnActor<AActor>(Loader.Compile());
	Check(FPurrBuild::Build(World) && !Load->bHasCompilerMessage && Match->Start(FString()), TEXT("a graph that streams a level builds"));
	for (int32 Frame = 0; Frame < 10; Frame++)
	{
		Match->Advance(1.0f / 60.0f);
	}
	auto Is = [Actor](const TCHAR* Name) { return Read<int32>(Actor, Name); };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      soon %d came %d here %d gone %d still %d"), Is(TEXT("Soon")), Is(TEXT("Came")), Is(TEXT("Here")), Is(TEXT("Gone")), Is(TEXT("Still")));
	Check(Is(TEXT("Came")) == Is(TEXT("Soon")) + 1 && Is(TEXT("Here")) == 1, TEXT("what's wired to Load Stream Level runs a tick later, with the level's Actors in the match"));
	Check(Is(TEXT("Gone")) == Is(TEXT("Came")) + 1 && Is(TEXT("Still")) == 0, TEXT("and what's wired to Unload Stream Level once they're gone"));
	Check(Read<bool>(Actor, TEXT("Had")) && !Read<bool>(Actor, TEXT("Has")), TEXT("and Is Level Loaded says which it is"));
	Match->Stop();
	Actor->Destroy();
}

// A class that code spawns at twice its scale has its collision sized by it, as Unreal sizes it: ABuilder spawns an
// ABlock of a meter at 2 (compiler/unreal/tests/rescale), whose box the editor writes with the scale it was sized by
static void CheckRescale(UPurrMatch* Match, UWorld* World)
{
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(20, 20, 1));
	ABuilder* Builder = World->SpawnActor<ABuilder>(FVector::ZeroVector, FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code spawns a class at a scale builds"));
	for (int32 Frame = 0; Frame < 600 && Builder->Ticks < 220; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	ABlock* Big = nullptr;
	for (TActorIterator<ABlock> It(World); It; ++It)
	{
		Big = *It;
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a block spawned at scale 2: %s"), Big ? *Big->GetActorLocation().ToString() : TEXT("none"));
	Check(Big && FMath::IsNearlyEqual(Big->GetActorLocation().Z, 100.0, 2.0), TEXT("a class spawned at twice its scale rests on a box twice as big"));
	Match->Stop();
	Builder->Destroy();
	Floor->Destroy();
}

// An Actor of a level, and one that code spawns, given another scale in the match (compiler/unreal/tests/resize): each of its
// boxes is as large from then on, and what's on it is up there, until it's of no size and that falls
static void CheckResize(UPurrMatch* Match, UWorld* World)
{
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(40, 40, 1));
	ASwell* Swell = World->SpawnActor<ASwell>(FVector(0, 0, 50), FRotator::ZeroRotator);
	Swell->Grows = FVector(3, 2, 2);
	AFeather* On = World->SpawnActor<AFeather>(FVector(0, 0, 130), FRotator::ZeroRotator), *Beside = World->SpawnActor<AFeather>(FVector(600, 0, 780), FRotator::ZeroRotator);
	UPhysicalMaterial* Still = NewObject<UPhysicalMaterial>(); // Nothing bounces, so each is at rest when it's read
	Still->Restitution = 0;
	for (AActor* One : TArray<AActor*>{ Swell, On, Beside, Floor })
	{
		One->ForEachComponent<UPrimitiveComponent>(false, [&](UPrimitiveComponent* Its) { Its->SetPhysMaterialOverride(Still); });
	}
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code gives an Actor another scale builds"));
	auto Until = [&](int32 Ticks)
	{
		for (int32 Frame = 0; Frame < 600 && On->Ticks < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at scale %s, what's on it at %f and beside it at %f"), *Swell->GetActorScale3D().ToString(), On->GetActorLocation().Z, Beside->GetActorLocation().Z);
	};
	Until(29);
	Check(FMath::IsNearlyEqual(On->GetActorLocation().Z, 120.0, 1.0), TEXT("a box stands on one of a meter"));
	Until(85);
	Check(FMath::IsNearlyEqual(On->GetActorLocation().Z, 170.0, 1.0) && FMath::IsNearlyEqual(Beside->GetActorLocation().Z, 170.0, 1.0) && Swell->GetActorScale3D().Equals(FVector(3, 2, 2), 0.001),
		TEXT("on twice that once code has made it so, and on its second box where that is then"));
	Until(130);
	Check(FMath::IsNearlyEqual(Beside->GetActorLocation().Z, 20.0, 1.0), TEXT("and falls where it's of no size"));
	Match->Stop();
	for (AActor* One : TArray<AActor*>{ Swell, On, Beside, Floor })
	{
		One->Destroy();
	}
}

// A level's Landscape is the match's ground: a crate stands on it where it's raised and where it isn't, and falls through
// where it's painted a hole. Its components are one field
static void CheckLand(UPurrMatch* Match, UWorld* World)
{
	// 127 by 127 heights a meter apart (four components of 63 quads), 3 m up in its middle, where the four meet: a height is
	// 32768 at the Landscape's own, and 128 more for each unit of its z scale
	const int32 Side = 127, Quads = 63;
	TArray<uint16> Heights;
	Heights.SetNum(Side * Side);
	FLandscapeImportLayerInfo Unseen(TEXT("Visibility"));
	Unseen.LayerInfo = ALandscapeProxy::VisibilityLayer;
	Unseen.LayerData.SetNumZeroed(Side * Side);
	for (int32 Y = 0; Y < Side; Y++)
	{
		for (int32 X = 0; X < Side; X++)
		{
			Heights[X + Y * Side] = X >= 48 && X < 80 && Y >= 48 && Y < 80 ? 32768 + 384 : 32768;
			Unseen.LayerData[X + Y * Side] = X >= 100 && X < 110 && Y >= 20 && Y < 30 ? 255 : 0;
		}
	}
	ALandscape* Land = World->SpawnActor<ALandscape>(FVector(-6300, -6300, 0), FRotator::ZeroRotator);
	Land->SetActorScale3D(FVector(100, 100, 100));
	TMap<FGuid, TArray<uint16>> HeightsOf;
	HeightsOf.Add(FGuid(), Heights);
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> LayersOf;
	LayersOf.Add(FGuid(), { Unseen });
	Land->Import(FGuid::NewGuid(), 0, 0, Side - 1, Side - 1, 1, Quads, HeightsOf, nullptr, LayersOf, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	// Each a meter and a half up, read before tick 60, when ACrate::Step throws it
	ACrate* High = World->SpawnActor<ACrate>(FVector(0, 0, 500), FRotator::ZeroRotator);
	ACrate* Low = World->SpawnActor<ACrate>(FVector(-5000, -5000, 200), FRotator::ZeroRotator);
	ACrate* Lost = World->SpawnActor<ACrate>(FVector(4200, -3800, 200), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with a Landscape builds"));
	FString Level;
	FFileHelper::LoadFileToString(Level, *(FPaths::ProjectIntermediateDir() / TEXT("PurrSource/level.purr")));
	TArray<FString> Fields;
	Level.ParseIntoArray(Fields, TEXT("Box3D.HeightFieldCollider"));
	Check(Fields.Num() == 2 && Fields[1].Contains(TEXT("baked = UnrealTerrain_")), TEXT("its four components are one field of the match, an asset of the build"));
	for (int32 Frame = 0; Frame < 600 && High->Ticks < 56; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      on the Landscape: raised %s, low %s, in its hole %s"), *High->GetActorLocation().ToString(), *Low->GetActorLocation().ToString(), *Lost->GetActorLocation().ToString());
	Check(FMath::IsNearlyEqual(High->GetActorLocation().Z, 350.0, 2.0), TEXT("a crate stands on a Landscape where it's raised"));
	Check(FMath::IsNearlyEqual(Low->GetActorLocation().Z, 50.0, 2.0), TEXT("and where it isn't"));
	Check(Lost->GetActorLocation().Z < -100, TEXT("and falls through where it's painted a hole"));
	Match->Stop();
	High->Destroy();
	Low->Destroy();
	Lost->Destroy();
	// However coarse its collision is, the match's ground is what Unreal's own bodies meet: each of its heights, and each hole
	for (const int32 Mip : { 0, 1, 2 })
	{
		Land->CollisionMipLevel = Mip;
		Land->RecreateCollisionComponents();
		TArray<FPurrGroundPart> Parts;
		Land->ForEachComponent<ULandscapeHeightfieldCollisionComponent>(false, [&Parts](const ULandscapeHeightfieldCollisionComponent* Of)
		{
			FString Said;
			FPurrGroundPart One;
			if (FPurrGroundPart::Read(Of, FString(), One, Said)) Parts.Add(MoveTemp(One));
		});
		TArray<const FPurrGroundPart*> All;
		for (const FPurrGroundPart& One : Parts) All.Add(&One);
		const TArray<FPurrGround> Grounds = FPurrGround::Of(All);
		const bool bOne = Parts.Num() == 4 && Grounds.Num() == 1;
		Check(bOne, *FString::Printf(TEXT("a Landscape of collision mip %d is one field"), Mip));
		if (!bOne) continue;
		const FPurrGround& Its = Grounds[0];
		const uint32* const Sizes = reinterpret_cast<const uint32*>(Its.Data.GetData() + 12);
		const float* const Steps = reinterpret_cast<const float*>(Sizes + 3);
		const int32 Columns = Sizes[0], Rows = Sizes[1];
		const float* const Tops = Steps + 3;
		const uint8* const Holed = Sizes[2] ? reinterpret_cast<const uint8*>(Tops + Columns * Rows) : nullptr;
		const auto Meets = [&](double X, double Z, double& At)
		{
			const FVector On = Its.Place.TransformPosition(FVector(X * Steps[0], 0, Z * Steps[2]));
			FHitResult Hit;
			const bool bMet = World->LineTraceSingleByChannel(Hit, On + FVector(0, 0, 2000), On - FVector(0, 0, 2000), ECC_WorldDynamic);
			At = Hit.ImpactPoint.Z - Its.Place.GetLocation().Z;
			return bMet;
		};
		int32 Seen = 0, Gaps = 0, Wrong = 0;
		double Furthest = 0;
		for (int32 Z = 0; Z < Rows - 1; Z++)
		{
			for (int32 X = 0; X < Columns - 1; X++)
			{
				double At = 0;
				const bool bHole = Holed && Holed[X + Z * (Columns - 1)];
				Gaps += bHole;
				Wrong += Meets(X + 0.5, Z + 0.5, At) == bHole;
				// A height of a quad beside a hole may be met or not
				const bool bBeside = Holed && (bHole || (X && Holed[X - 1 + Z * (Columns - 1)]) || (Z && Holed[X + (Z - 1) * (Columns - 1)]) || (X && Z && Holed[X - 1 + (Z - 1) * (Columns - 1)]));
				if (X && Z && !bBeside)
				{
					const bool bMet = Meets(X, Z, At);
					Seen++;
					Furthest = FMath::Max(Furthest, bMet ? FMath::Abs(At - Tops[X + Z * Columns]) : 10000.0);
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      mip %d: %d by %d, %d heights at most %f off, %d holes, %d quads wrong"), Mip, Columns, Rows, Seen, Furthest, Gaps, Wrong);
		Check(Seen > 500 && Gaps > 0 && !Wrong && Furthest < 0.5, TEXT("and where Unreal's own bodies meet it"));
	}
	Land->Destroy();
}

// A Static Mesh whose collision is its triangles (Use Complex Collision As Simple) is the match's ground as they are:
// a plane, which has no simple collision of its own, 10 m across and 1 m up, with a crate dropped on it
static void CheckComplex(UPurrMatch* Match, UWorld* World)
{
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UBodySetup* Setup = Plane->GetBodySetup();
	const ECollisionTraceFlag Was = Setup->CollisionTraceFlag;
	Setup->CollisionTraceFlag = CTF_UseComplexAsSimple;
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, 100), FRotator::ZeroRotator);
	Floor->GetStaticMeshComponent()->SetStaticMesh(Plane);
	Floor->SetActorScale3D(FVector(10, 10, 1));
	// Two of a mesh of more triangles, off to the side: it's one file beside the match's text, and both name it
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	const ECollisionTraceFlag BallWas = Ball->GetBodySetup()->CollisionTraceFlag;
	Ball->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
	AStaticMeshActor* Balls[2];
	for (int32 i = 0; i < 2; i++)
	{
		Balls[i] = World->SpawnActor<AStaticMeshActor>(FVector(3000 + 5000 * i, 0, 0), FRotator::ZeroRotator);
		Balls[i]->GetStaticMeshComponent()->SetStaticMesh(Ball);
	}
	Balls[0]->SetActorScale3D(FVector(40, 40, 1)); // All but flat where a crate comes down on it, half a meter up
	ACrate* Other = World->SpawnActor<ACrate>(ACrate::StaticClass(), FVector(3000, 0, 150), FRotator::ZeroRotator);
	// A Blueprint of the crate, whose On Hit (Simulated) keeps how fast it landed
	FDrawing Bumper(TEXT("BP_Bumper"), ACrate::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Bumper.Blueprint, TEXT("Hardest"), FDrawing::Type(S::PC_Real));
	Bumper.Compile();
	UEdGraphNode* Hit = Bumper.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node) { Node->Event = FHit::StaticStruct(); });
	GetDefault<S>()->SplitPin(Bumper.Pin(Hit, TEXT("Event"), EGPD_Output));
	UEdGraphNode* Most = Bumper.Call(UKismetMathLibrary::StaticClass(), TEXT("FMax"));
	Bumper.Wire(Bumper.Get(TEXT("Hardest")), TEXT("Hardest"), Most, TEXT("A"));
	Bumper.Wire(Hit, TEXT("Event_Speed"), Most, TEXT("B"));
	UEdGraphNode* Keep = Bumper.Set(TEXT("Hardest"));
	Bumper.Wire(Most, TEXT("ReturnValue"), Keep, TEXT("Hardest"));
	Bumper.Then(Hit, Keep);
	ACrate* Crate = World->SpawnActor<ACrate>(Bumper.Compile(), FVector(100, -50, 300), FRotator::ZeroRotator);
	// Two Blueprints whose root is that mesh, of no Purr Body: its triangles, where its first tick puts it, 30 cm up. With a
	// Purr Body it has none, which the Output Log says
	auto Slab = [Ball](const TCHAR* Name, bool bBody)
	{
		FDrawing Made(Name, ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = Made.Blueprint->SimpleConstructionScript;
		USCS_Node* Top = Parts->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("Top"));
		UStaticMeshComponent* Mesh = CastChecked<UStaticMeshComponent>(Top->ComponentTemplate);
		Mesh->SetStaticMesh(Ball);
		Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Parts->AddNode(Top);
		if (bBody)
		{
			Parts->AddNode(Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body")));
			return Made.Compile();
		}
		FBlueprintEditorUtils::AddMemberVariable(Made.Blueprint, TEXT("Up"), FDrawing::Type(S::PC_Boolean));
		Made.Compile();
		UEdGraphNode* If = Made.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		UEdGraphNode* Raise = Made.Call(AActor::StaticClass(), TEXT("K2_AddActorWorldOffset"));
		UEdGraphNode* Did = Made.Set(TEXT("Up"));
		Made.Then(Made.Event(TEXT("SimulatedTick")), If);
		Made.Wire(Made.Get(TEXT("Up")), TEXT("Up"), If, TEXT("Condition"));
		Made.Wire(If, TEXT("else"), Raise, TEXT("execute"));
		Made.Say(Raise, TEXT("DeltaLocation"), TEXT("0,0,30"));
		Made.Then(Raise, Did);
		Made.Say(Did, TEXT("Up"), TEXT("true"));
		return Made.Compile();
	};
	AActor* Slabs[2];
	for (int32 i = 0; i < 2; i++)
	{
		Slabs[i] = World->SpawnActor<AActor>(Slab(i ? TEXT("BP_HeavySlab") : TEXT("BP_Slab"), i > 0), FVector(-3000, 6000 * i, 0), FRotator::ZeroRotator);
		Slabs[i]->SetActorScale3D(FVector(40, 40, 1));
	}
	ACrate* Third = World->SpawnActor<ACrate>(ACrate::StaticClass(), FVector(-3000, 0, 180), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with a mesh of complex collision builds"));
	FString Text;
	FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Intermediate/PurrSource/level.purr")));
	auto Count = [&Text](const TCHAR* What) { int32 n = 0; for (int32 At = 0; (At = Text.Find(What, ESearchCase::CaseSensitive, ESearchDir::FromStart, At)) != INDEX_NONE; At++) n++; return n; };
	TArray<FString> Meshes;
	IFileManager::Get().FindFiles(Meshes, *(FPaths::ProjectDir() / TEXT("Intermediate/PurrSource/meshes/*.mesh")), true, false);
	Check(Count(TEXT("asset List<byte> UnrealMesh_")) == 2 && Count(TEXT("{ baked = UnrealMesh_")) == 4 && Meshes.Num() == 2,
		TEXT("and a mesh that's in three places is one file, beside the plane's"));
	for (int32 Frame = 0; Frame < 600 && Crate->Ticks < 56; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      on the complex plane: %s"), *Crate->GetActorLocation().ToString());
	Check(FMath::IsNearlyEqual(Crate->GetActorLocation().Z, 150.0, 2.0), TEXT("a crate stands on a mesh whose collision is its triangles"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      on the big mesh: %s"), *Other->GetActorLocation().ToString());
	Check(FMath::IsNearlyEqual(Other->GetActorLocation().Z, 100.0, 2.0), TEXT("and one on a mesh big enough to be a file"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      on the slab: %s, at %s"), *Third->GetActorLocation().ToString(), *Slabs[0]->GetActorLocation().ToString());
	Check(FMath::IsNearlyEqual(Third->GetActorLocation().Z, 130.0, 2.0), TEXT("and one on a simulated Actor of its triangles, where its graph put it"));
	// It falls a meter and a half: 542 cm a second where it lands, less what a tick's step leaves out
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a Blueprint's On Hit heard %.0f"), Read<double>(Crate, TEXT("Hardest")));
	Check(FMath::IsWithin(Read<double>(Crate, TEXT("Hardest")), 450.0, 550.0), TEXT("and a Blueprint's On Hit (Simulated) hears how fast it landed"));
	Match->Stop();
	Crate->Destroy();
	Other->Destroy();
	Third->Destroy();
	Slabs[0]->Destroy();
	Slabs[1]->Destroy();
	Floor->Destroy();
	Balls[0]->Destroy();
	Balls[1]->Destroy();
	Ball->GetBodySetup()->CollisionTraceFlag = BallWas;
	Setup->CollisionTraceFlag = Was;
}

// What a body meets, changed in the match (compiler/unreal/tests/channels), by C++ and by a Blueprint's graph
static void CheckChannels(UPurrMatch* Match, UWorld* World)
{
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll")); // What is of the level's own, which the ghosts fade to
	Floor->SetActorScale3D(FVector(100, 10, 1));
	FDrawing Shade(TEXT("BP_Shade"), AGhost::StaticClass());
	UEdGraphNode* Tick = Shade.Event(TEXT("SimulatedTick"));
	UEdGraphNode* Set = Shade.Call(UPurrBodyComponent::StaticClass(), TEXT("SetCollisionResponseToAllChannels"));
	Shade.Wire(Shade.Get(TEXT("Body")), TEXT("Body"), Set, TEXT("self"));
	Shade.Say(Set, TEXT("NewResponse"), TEXT("ECR_Ignore"));
	Shade.Then(Tick, Set);
	UClass* Class = Shade.Compile();
	TArray<AGhost*> Ghosts;
	auto Haunts = [&](UClass* Of, double X, double Z, int32 Haunt)
	{
		AGhost* One = World->SpawnActor<AGhost>(Of, FVector(X, 0, Z), FRotator::ZeroRotator);
		One->Named = FString::Printf(TEXT("ghost %d"), Ghosts.Num());
		One->Haunt = Haunt;
		Ghosts.Add(One);
		return One;
	};
	const AGhost* Sinks = Haunts(AGhost::StaticClass(), 0, 50, 1);
	const AGhost* Stays = Haunts(AGhost::StaticClass(), 900, 50, 2);
	const AGhost* Under = Haunts(AGhost::StaticClass(), 1800, 50, 0);
	const AGhost* Over = Haunts(AGhost::StaticClass(), 1800, 150, 3);
	AGhost* Rider = Haunts(AGhost::StaticClass(), 2700, 400, 0);
	const AGhost* Shown = Haunts(Class, 3600, 50, 0);
	AGate* Gate = World->SpawnActor<AGate>(FVector(2700, 0, 300), FRotator::ZeroRotator);
	Gate->Turns = Rider;
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code changes what its bodies meet builds"));
	for (int32 Frame = 0; Frame < 400 && Gate->Ticks < 62; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      sinks %.0f, stays %.0f, under %.0f, over %.0f into %d, rider %.0f, a graph's %.0f, the gate met %d"), Sinks->GetActorLocation().Z, Stays->GetActorLocation().Z,
		Under->GetActorLocation().Z, Over->GetActorLocation().Z, Over->Into, Rider->GetActorLocation().Z, Shown->GetActorLocation().Z, Gate->Met);
	Check(Sinks->GetActorLocation().Z < 0, TEXT("a body whose code has it ignore the level falls through it"));
	Check(FMath::IsNearlyEqual(Stays->GetActorLocation().Z, 50.0, 1.0), TEXT("one that stops at it again stands on it"));
	Check(Over->Into == 1 && Over->GetActorLocation().Z < 149, TEXT("one that overlaps what it stood on sinks into it, and hears so once"));
	Check(Rider->GetActorLocation().Z < 100 && Gate->Met == 15, TEXT("a gate lets through what isn't of the kind it stops, and a trace meets it once it blocks that"));
	Check(Shown->GetActorLocation().Z < 0, TEXT("and a Blueprint's Set Collision Response to All Channels does as much"));
	Match->Stop();
	for (AGhost* One : Ghosts)
	{
		One->Destroy();
	}
	Gate->Destroy();
	Floor->Destroy();
}

// A level's Physics Constraints, each of which holds a weight that stands out 2 m to its side
static void CheckJoints(UPurrMatch* Match, UWorld* World)
{
	FDrawing Weight(TEXT("BP_Weight"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* Parts = Weight.Blueprint->SimpleConstructionScript;
	USCS_Node* Ball = Parts->CreateNode(USphereComponent::StaticClass(), TEXT("Ball"));
	CastChecked<USphereComponent>(Ball->ComponentTemplate)->SetSphereRadius(10);
	CastChecked<USphereComponent>(Ball->ComponentTemplate)->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Parts->AddNode(Ball);
	Parts->AddNode(Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body")));
	FBlueprintEditorUtils::AddMemberVariable(Weight.Blueprint, TEXT("Pull"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
	Weight.Compile();
	UEdGraphNode* Broken = Weight.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node) { Node->Event = FConstraintBroken::StaticStruct(); });
	GetDefault<S>()->SplitPin(Weight.Pin(Broken, TEXT("Event"), EGPD_Output));
	UEdGraphNode* Keep = Weight.Set(TEXT("Pull"));
	Weight.Wire(Broken, TEXT("Event_Force"), Keep, TEXT("Pull"));
	Weight.Then(Broken, Keep);
	UClass* Class = Weight.Compile();
	TArray<AActor*> Made;
	// Where it is and how it's turned, and which of its axes are free: twist, swing 1, swing 2
	auto Hold = [&](double Y, const FRotator& Turned, EAngularConstraintMotion Twist, EAngularConstraintMotion Swing1, EAngularConstraintMotion Swing2, float Degrees, ASimulatedActor* To = nullptr)
	{
		ASimulatedActor* One = World->SpawnActor<ASimulatedActor>(Class, FVector(To ? 240 : 200, Y, 500), FRotator(0, 70, 0));
		APhysicsConstraintActor* Joint = World->SpawnActor<APhysicsConstraintActor>(FVector(To ? 200 : 0, Y, 500), Turned);
		UPhysicsConstraintComponent* Is = Joint->GetConstraintComp();
		Is->ConstraintActor1 = One;
		Is->ConstraintActor2 = To;
		Is->ConstraintInstance.SetAngularTwistLimit(Twist, Degrees);
		Is->ConstraintInstance.SetAngularSwing1Limit(Swing1, Degrees);
		Is->ConstraintInstance.SetAngularSwing2Limit(Swing2, Degrees);
		Made.Add(One);
		Made.Add(Joint);
		return TPair<ASimulatedActor*, FConstraintInstance*>(One, &Is->ConstraintInstance);
	};
	const FRotator Level = FRotator::ZeroRotator, Across(0, 90, 0); // ...its x along the world's y
	ASimulatedActor* Socket = Hold(0, Level, ACM_Free, ACM_Free, ACM_Free, 0).Key;
	ASimulatedActor* Hinge = Hold(1000, Across, ACM_Free, ACM_Locked, ACM_Locked, 0).Key;
	ASimulatedActor* Door = Hold(2000, Level, ACM_Locked, ACM_Locked, ACM_Limited, 30).Key; // Swing 2 is about its y
	ASimulatedActor* Cone = Hold(3000, Level, ACM_Free, ACM_Limited, ACM_Limited, 30).Key;
	const TPair<ASimulatedActor*, FConstraintInstance*> Slider = Hold(4000, Level, ACM_Locked, ACM_Locked, ACM_Locked, 0);
	Slider.Value->SetLinearLimits(LCM_Locked, LCM_Locked, LCM_Limited, 100);
	ASimulatedActor* Fixed = Hold(5000, Level, ACM_Locked, ACM_Locked, ACM_Locked, 0).Key;
	ASimulatedActor* Onto = Hold(5000, Level, ACM_Locked, ACM_Locked, ACM_Locked, 0, Fixed).Key;
	const TPair<ASimulatedActor*, FConstraintInstance*> Weak = Hold(6000, Level, ACM_Locked, ACM_Locked, ACM_Locked, 0);
	Weak.Value->SetLinearBreakable(true, 1);
	ASimulatedActor* Uneven = Hold(7000, Level, ACM_Free, ACM_Limited, ACM_Free, 30).Key; // The match has none of it, which is said

	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with Physics Constraints builds"));
	bool bHeld = true, bInPlane = true;
	double Lowest = 500;
	for (int32 Frame = 0; Frame < 900 && Match->GetTick() < 300; Frame++)
	{
		Match->Advance(1 / 60.0f);
		bHeld &= FMath::IsNearlyEqual(FVector::Dist(Socket->GetActorLocation(), FVector(0, 0, 500)), 200.0, 3.0);
		bHeld &= FMath::IsNearlyEqual(FVector::Dist(Hinge->GetActorLocation(), FVector(0, 1000, 500)), 200.0, 3.0);
		bInPlane &= FMath::IsNearlyEqual(Hinge->GetActorLocation().Y, 1000.0, 1.0);
		Lowest = FMath::Min3(Lowest, Socket->GetActorLocation().Z, Hinge->GetActorLocation().Z);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      lowest %f, door %s, cone %s, slider %s, fixed %s and %s, weak %s, uneven %s"), Lowest, *Door->GetActorLocation().ToString(), *Cone->GetActorLocation().ToString(),
		*Slider.Key->GetActorLocation().ToString(), *Fixed->GetActorLocation().ToString(), *Onto->GetActorLocation().ToString(), *Weak.Key->GetActorLocation().ToString(), *Uneven->GetActorLocation().ToString());
	Check(bHeld && Lowest < 310, TEXT("a weight swings from its constraint, as far from it as it was"));
	Check(bInPlane, TEXT("in its plane where one axis is free"));
	Check(FMath::IsNearlyEqual(Door->GetActorLocation().Z, 400.0, 5.0), TEXT("to the limit of one that has it"));
	Check(FMath::IsNearlyEqual(Cone->GetActorLocation().Z, 400.0, 5.0), TEXT("and of two swings"));
	Check(Slider.Key->GetActorLocation().Equals(FVector(200, 4000, 400), 3.0), TEXT("one that slides goes to its limit"));
	Check(Fixed->GetActorLocation().Equals(FVector(200, 5000, 500), 3.0) && Onto->GetActorLocation().Equals(FVector(240, 5000, 500), 3.0), TEXT("one with nothing free holds two Actors where they are"));
	Check(Weak.Key->GetActorLocation().Z < 0, TEXT("and breaks by its threshold"));
	Check(Read<FVector>(Weak.Key, TEXT("Pull")).Size() > 1 && Read<FVector>(Fixed, TEXT("Pull")).IsZero(), TEXT("which a Blueprint's On Constraint Broken (Simulated) hears, with what it was held by"));
	Check(Uneven->GetActorLocation().Z < 0, TEXT("one the match has no joint for is left out"));
	Match->Stop();
	for (AActor* One : Made)
	{
		One->Destroy();
	}
}

// An Actor's TBehaviorTree, and one of a class above it (compiler/unreal/tests/trees)
static void CheckTrees(UPurrMatch* Match, UWorld* World)
{
	ASentinel* Sentinel = World->SpawnActor<ASentinel>();
	ALookout* Lookout = World->SpawnActor<ALookout>();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose Actors have behavior trees builds"));
	for (int32 Frame = 0; Frame < 120 && Match->GetTick() < 20; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d steps, at %s, %d shouts"), Sentinel->Steps, *Sentinel->GetActorLocation().ToString(), Lookout->Shouts);
	Check(Sentinel->Steps > 2 && Sentinel->GetActorLocation().Equals(FVector(300, 0, 0)) && !Sentinel->bSees, TEXT("one patrols, sees, chases until it's there, and patrols again"));
	Check(Lookout->Shouts > 4 && Lookout->Steps == 0 && Lookout->Said == EBehaviorStatus::Success, TEXT("and one with two trees runs both, its own Patrol in the first"));
	Match->Stop();
	Sentinel->Destroy();
	Lookout->Destroy();
}

// Whole-numbered vectors and FVector4: of the level's Details, in maps, sets, arrays and USTRUCTs, given to a command and a
// view call (compiler/unreal/tests/cells), and Blueprint's nodes of them
static void CheckCells(UPurrMatch* Match, UWorld* World)
{
	FDrawing Tiles(TEXT("BP_Tiles"), ACellBoard::StaticClass());
	const FEdGraphPinType Cell = FDrawing::Type(S::PC_Struct, TBaseStructure<FIntPoint>::Get()), Block = FDrawing::Type(S::PC_Struct, TBaseStructure<FIntVector>::Get());
	FBlueprintEditorUtils::AddMemberVariable(Tiles.Blueprint, TEXT("Spot"), Cell);
	FBlueprintEditorUtils::AddMemberVariable(Tiles.Blueprint, TEXT("Cube"), Block);
	FBlueprintEditorUtils::AddMemberVariable(Tiles.Blueprint, TEXT("Words"), FDrawing::Type(S::PC_String));
	FBlueprintEditorUtils::AddMemberVariable(Tiles.Blueprint, TEXT("Below"), FDrawing::Type(S::PC_Int));
	Tiles.Compile();
	UEdGraphNode* Joined = Tiles.Event(TEXT("OnPlayerJoined"));
	UEdGraphNode* Give = Tiles.Call(ASimulatedActor::StaticClass(), TEXT("GiveOwnership"));
	Tiles.Wire(Joined, TEXT("Player"), Give, TEXT("Player"));
	Tiles.Then(Joined, Give);
	UEdGraphNode* Made = Tiles.Add<UK2Node_MakeStruct>([](UK2Node_MakeStruct* Node) { Node->StructType = TBaseStructure<FIntPoint>::Get(); });
	Tiles.Say(Made, TEXT("X"), TEXT("3"));
	Tiles.Say(Made, TEXT("Y"), TEXT("-4"));
	UEdGraphNode* Twice = Tiles.Call(UKismetMathLibrary::StaticClass(), TEXT("Multiply_IntPointInt"));
	Tiles.Wire(Made, TEXT("IntPoint"), Twice, TEXT("A"));
	Tiles.Say(Twice, TEXT("B"), TEXT("2"));
	UEdGraphNode* Less = Tiles.Call(UKismetMathLibrary::StaticClass(), TEXT("Subtract_IntPointIntPoint"));
	Tiles.Wire(Twice, TEXT("ReturnValue"), Less, TEXT("A"));
	Tiles.Say(Less, TEXT("B"), TEXT("(X=1,Y=10)"));
	UEdGraphNode* Spot = Tiles.Set(TEXT("Spot"));
	Tiles.Wire(Less, TEXT("ReturnValue"), Spot, TEXT("Spot"));
	Tiles.Then(Tiles.Event(TEXT("SimulatedTick")), Spot);
	UEdGraphNode* Text = Tiles.Call(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntPointToString"));
	Tiles.Wire(Tiles.Get(TEXT("Spot")), TEXT("Spot"), Text, TEXT("InIntPoint"));
	UEdGraphNode* Words = Tiles.Set(TEXT("Words"));
	Tiles.Wire(Text, TEXT("ReturnValue"), Words, TEXT("Words"));
	Tiles.Then(Spot, Words);
	UEdGraphNode* Cube = Tiles.Set(TEXT("Cube"));
	Tiles.Say(Cube, TEXT("Cube"), TEXT("(X=7,Y=8,Z=-9)"));
	Tiles.Then(Words, Cube);
	UEdGraphNode* Parts = Tiles.Add<UK2Node_BreakStruct>([](UK2Node_BreakStruct* Node) { Node->StructType = TBaseStructure<FIntVector>::Get(); });
	Tiles.Wire(Tiles.Get(TEXT("Cube")), TEXT("Cube"), Parts, TEXT("IntVector"));
	UEdGraphNode* Below = Tiles.Set(TEXT("Below"));
	Tiles.Wire(Parts, TEXT("Z"), Below, TEXT("Below"));
	Tiles.Then(Cube, Below);
	ACellBoard* Board = World->SpawnActor<ACellBoard>(Tiles.Compile(), FVector(120, 130, 7), FRotator::ZeroRotator);
	Board->Size = FIntPoint(4, 2);
	Board->Corner = FIntVector(5, 6, -7);
	Board->Tint = FVector4(0.5, 0.25, 2, 8);
	Board->Tiles = { { FIntPoint(9, -9), 77 } };
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code counts in cells builds"));
	for (int32 Frame = 0; Frame < 120 && Board->Ticks < 4; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	Check(Board->Size == FIntPoint(4, 2) && Board->Tiles.Num() == 8 && Board->Tiles.FindRef(FIntPoint(9, -9)) == 77 && Board->Tiles.FindRef(FIntPoint(0, 0)) == 50
		&& Board->Tiles.FindRef(FIntPoint(3, 1)) == 7 && !Board->Tiles.Contains(FIntPoint(2, 1)), TEXT("a TMap by FIntPoint starts as the level has it, and is shown as the match has it"));
	Check(Board->Filled.Num() == 3 && Board->Filled.Contains(FIntVector(5, 6, -7)) && Board->Mark.Cell == FIntPoint(4, 3) && Board->Mark.Plane == FVector4(0, 0, 0, 1),
		TEXT("a TSet of FIntVector, and those in a USTRUCT"));
	Check(Board->Shown == FIntPoint(4, 3) && Board->ShownBlock == FIntVector(5, 6, -7) && Board->ShownColor == FVector4(0.5, 0.25, 2, 8), TEXT("a view call is handed each"));
	const int32 Way = Board->Way.Num();
	Board->Place(FIntPoint(1, 0));
	for (int32 Frame = 0; Frame < 60 && Board->Way.Num() == Way; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	Check(Way == 4 && Board->Way.Num() == 5 && Board->Way[3] == FIntPoint(2, 9) && Board->Way[4] == FIntPoint(1, 0), TEXT("and so is a command"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s '%s' %s %d"), *Read<FIntPoint>(Board, TEXT("Spot")).ToString(), *Read<FString>(Board, TEXT("Words")), *Read<FIntVector>(Board, TEXT("Cube")).ToString(), Read<int32>(Board, TEXT("Below")));
	Check(Read<FIntPoint>(Board, TEXT("Spot")) == FIntPoint(5, -18) && Read<FString>(Board, TEXT("Words")) == TEXT("X=5 Y=-18") && Read<FIntVector>(Board, TEXT("Cube")) == FIntVector(7, 8, -9)
		&& Read<int32>(Board, TEXT("Below")) == -9, TEXT("Blueprint makes them, does sums with them, breaks them and writes them"));
	Match->Stop();
	Board->Destroy();
}

// The match's own meshes: ground made in C++ and in a graph, stood on and walked over, and read by this machine's code to draw it
static void CheckMeshes(UPurrMatch* Match, UWorld* World)
{
	FDrawing Quarry(TEXT("BP_Quarry"), AIsland::StaticClass());
	const FEdGraphPinType Mesh = FDrawing::Type(S::PC_Struct, FMatchMesh::StaticStruct()), Int = FDrawing::Type(S::PC_Int), Point = FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get());
	const TPair<const TCHAR*, FEdGraphPinType> Variables[] = {
		{ TEXT("Rock"), Mesh }, { TEXT("Spare"), Mesh }, { TEXT("Walks"), FDrawing::Type(S::PC_Struct, FMatchNavMesh::StaticStruct()) },
		{ TEXT("Corners"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get(), EPinContainerType::Array) }, { TEXT("Faces"), Int }, { TEXT("Merged"), Int }, { TEXT("On"), Int },
		{ TEXT("Top"), Point }, { TEXT("Floor"), Point }, { TEXT("Edge"), Point }, { TEXT("Whole"), FDrawing::Type(S::PC_Boolean) }, { TEXT("Tangents"), FDrawing::Type(S::PC_Boolean) },
		{ TEXT("Added"), FDrawing::Type(S::PC_Boolean) }, { TEXT("Ends"), FDrawing::Type(S::PC_Boolean) } };
	for (const TPair<const TCHAR*, FEdGraphPinType>& One : Variables) FBlueprintEditorUtils::AddMemberVariable(Quarry.Blueprint, One.Key, One.Value);
	for (const TCHAR* Name : { TEXT("Found"), TEXT("Was") }) FBlueprintEditorUtils::AddMemberVariable(Quarry.Blueprint, Name, FDrawing::Type(S::PC_Byte, StaticEnum<EPathStatus>()), TEXT("Invalid"));
	Quarry.Compile();
	UEdGraphNode* Last = Quarry.Event(TEXT("OnSpawned"));
	const auto Do = [&](UEdGraphNode* Node) { Quarry.Then(Last, Node); return Last = Node; };
	const auto Node = [&](const TCHAR* Name, const TCHAR* Of) // One of the match's, on a variable
	{
		UEdGraphNode* Is = Quarry.Call(UPurrMatchNodes::StaticClass(), Name);
		Quarry.Wire(Quarry.Get(Of), Of, Is, FString(Name).StartsWith(TEXT("MatchNavMesh")) && FCString::Strcmp(Name, TEXT("MatchNavMeshFromMesh")) ? TEXT("Nav") : TEXT("Mesh"));
		return Is;
	};
	const auto Keep = [&](UEdGraphNode* From, const TCHAR* Out, const TCHAR* To) { UEdGraphNode* Is = Quarry.Set(To); Quarry.Wire(From, Out, Is, To); return Do(Is); };
	UEdGraphNode* Box = Do(Node(TEXT("MatchMeshAddBox"), TEXT("Rock")));
	Quarry.Say(Box, TEXT("Center"), TEXT("0, 0, -20"));
	Quarry.Say(Box, TEXT("Size"), TEXT("400, 400, 200"));
	Keep(Box, TEXT("ReturnValue"), TEXT("Added"));
	UEdGraphNode* Grid = Do(Node(TEXT("MatchMeshAddGrid"), TEXT("Rock")));
	Quarry.Say(Grid, TEXT("Center"), TEXT("0, 0, -500"));
	Quarry.Say(Grid, TEXT("Size"), TEXT("(X=200,Y=200)"));
	Quarry.Say(Grid, TEXT("Cells"), TEXT("(X=2,Y=2)"));
	UEdGraphNode* Ball = Do(Node(TEXT("MatchMeshAddSphere"), TEXT("Rock")));
	Quarry.Say(Ball, TEXT("Center"), TEXT("0, 0, -800"));
	Quarry.Say(Ball, TEXT("Segments"), TEXT("8"));
	Quarry.Say(Ball, TEXT("Rings"), TEXT("4"));
	UEdGraphNode* Post = Do(Node(TEXT("MatchMeshAddCylinder"), TEXT("Rock")));
	Quarry.Say(Post, TEXT("Center"), TEXT("0, 0, -1000"));
	Quarry.Say(Post, TEXT("Segments"), TEXT("8"));
	Quarry.Wire(Quarry.Get(TEXT("Spare")), TEXT("Spare"), Do(Node(TEXT("MatchMeshAppend"), TEXT("Rock"))), TEXT("Other"));
	Quarry.Say(Do(Node(TEXT("MatchMeshTransform"), TEXT("Rock"))), TEXT("Offset"), TEXT("0, 0, 10"));
	Do(Node(TEXT("MatchMeshFlipWinding"), TEXT("Rock")));
	Do(Node(TEXT("MatchMeshFlipWinding"), TEXT("Rock")));
	Do(Node(TEXT("MatchMeshRecalculateNormals"), TEXT("Rock")));
	Keep(Do(Node(TEXT("MatchMeshRecalculateTangents"), TEXT("Rock"))), TEXT("ReturnValue"), TEXT("Tangents"));
	Keep(Do(Node(TEXT("MatchMeshWeld"), TEXT("Rock"))), TEXT("ReturnValue"), TEXT("Merged"));
	Keep(Node(TEXT("MatchMeshTriangleCount"), TEXT("Rock")), TEXT("ReturnValue"), TEXT("Faces"));
	Keep(Node(TEXT("MatchMeshIsValid"), TEXT("Rock")), TEXT("ReturnValue"), TEXT("Whole"));
	UEdGraphNode* Parts = Quarry.Add<UK2Node_BreakStruct>([](UK2Node_BreakStruct* Is) { Is->StructType = FindObjectChecked<UScriptStruct>(nullptr, TEXT("/Script/CoreUObject.Box")); });
	Quarry.Wire(Node(TEXT("MatchMeshGetBounds"), TEXT("Rock")), TEXT("ReturnValue"), Parts, TEXT("Box"));
	Keep(Parts, TEXT("Max"), TEXT("Top"));
	Do(Node(TEXT("MatchMeshClear"), TEXT("Spare")));
	UEdGraphNode* Body = Quarry.Call(AActor::StaticClass(), TEXT("GetComponentByClass"));
	Quarry.Choose(Body, TEXT("ComponentClass"), UPurrBodyComponent::StaticClass());
	UEdGraphNode* Stand = Do(Quarry.Call(UPurrBodyComponent::StaticClass(), TEXT("SetMesh")));
	Quarry.Wire(Body, TEXT("ReturnValue"), Stand, TEXT("self"));
	Quarry.Wire(Quarry.Get(TEXT("Rock")), TEXT("Rock"), Stand, TEXT("Mesh"));
	Keep(Do(Node(TEXT("MatchNavMeshFromMesh"), TEXT("Rock"))), TEXT("ReturnValue"), TEXT("Walks"));
	UEdGraphNode* Find = Do(Node(TEXT("MatchNavMeshFindPath"), TEXT("Walks")));
	Quarry.Say(Find, TEXT("From"), TEXT("-150, -150, 90"));
	Quarry.Say(Find, TEXT("To"), TEXT("150, 150, 90"));
	Keep(Find, TEXT("ReturnValue"), TEXT("Found"));
	Keep(Find, TEXT("Corners"), TEXT("Corners"));
	UEdGraphNode* Near = Do(Node(TEXT("MatchNavMeshNearest"), TEXT("Walks")));
	Quarry.Say(Near, TEXT("Point"), TEXT("0, 0, 200"));
	Keep(Near, TEXT("ReturnValue"), TEXT("On"));
	Keep(Near, TEXT("OnSurface"), TEXT("Floor"));
	UEdGraphNode* Ray = Do(Node(TEXT("MatchNavMeshRaycast"), TEXT("Walks")));
	Quarry.Say(Ray, TEXT("From"), TEXT("0, 0, 90"));
	Quarry.Say(Ray, TEXT("To"), TEXT("1000, 0, 90"));
	Keep(Ray, TEXT("ReturnValue"), TEXT("Ends"));
	Keep(Ray, TEXT("Stop"), TEXT("Edge"));
	AIsland* Ground = World->SpawnActor<AIsland>();
	AIsland* Rock = World->SpawnActor<AIsland>(Quarry.Compile(), FVector(5000, 0, 0), FRotator::ZeroRotator);
	FMatchMesh One; // Far below, where nothing meets it
	One.Vertices = { FVector(0, 0, -3000), FVector(100, 0, -3000), FVector(0, 100, -3000) };
	One.Indices = { 0, 1, 2 };
	One.Normals = { FVector::UpVector, FVector::UpVector, FVector::UpVector };
	One.Tangents = { FVector4(1, 0, 0, 1), FVector4(1, 0, 0, 1), FVector4(1, 0, 0, 1) };
	One.UVs = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(0, 1) };
	Ground->Ground = One;
	*Rock->GetClass()->FindPropertyByName(TEXT("Spare"))->ContainerPtrToValuePtr<FMatchMesh>(Rock) = One;
	Check(One.IsValid() && One.GetTriangles() == TArray<int32>({ 0, 2, 1 }), TEXT("a mesh made on this machine is whole, and Unreal draws its triangles in the other order"));
	One.Indices = { 0, 1, 3 };
	Check(!One.IsValid(), TEXT("and one with a corner it doesn't have isn't"));
	ABoulder* Boulders[] = { World->SpawnActor<ABoulder>(FVector(0, 400, 200), FRotator::ZeroRotator), World->SpawnActor<ABoulder>(FVector(5100, 0, 300), FRotator::ZeroRotator) };
	Boulders[0]->On = Ground;
	Boulders[1]->On = Rock;
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose ground is made in the match builds"));
	FVector Rests[2];
	for (int32 Frame = 0; Frame < 600 && Boulders[0]->Next.IsZero(); Frame++)
	{
		Match->Advance(1 / 60.0f);
		for (int32 i = 0; i < 2; i++) Rests[i] = Boulders[i]->GetActorLocation();
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d %s, %s and %s"), Ground->Triangles, *Boulders[0]->Next.ToString(), *Rests[0].ToString(), *Rests[1].ToString());
	Check(Ground->Triangles == 129 && Ground->Ground.IsValid() && Ground->Ground.TriangleCount() == 153 && Ground->Ground.Tangents.Num() == Ground->Ground.Vertices.Num(), TEXT("it starts with the triangle the level gave it, and is shown as the match has it"));
	Check(Ground->Ground.Vertices.ContainsByPredicate([](const FVector& At) { return At.Equals(FVector(0, 0, 100), 0.01); }) && Ground->Ground.UVs.ContainsByPredicate([](const FVector2D& At) { return At.Equals(FVector2D(1, 1), 0.01); })
		&& Ground->Ground.GetBounds().Max.Equals(FVector(800, 800, 950), 0.01), TEXT("its points and its UVs in Unreal's axes and centimeters"));
	const TArray<int32> Drawn = Ground->Ground.GetTriangles();
	const auto At = [&](int32 Corner) { return Drawn.IsValidIndex(Corner) ? Ground->Ground.Vertices[Drawn[Corner]] : FVector::ZeroVector; };
	Check(((At(5) - At(3)) ^ (At(4) - At(3))).Z > 0 && Ground->Ground.Normals[Drawn[3]].Z > 0, TEXT("and its triangles the way round Unreal draws the ground from above"));
	Check(FMath::IsNearlyEqual(Rests[0].Z, 50, 1), TEXT("a body rests on it"));
	Check(Ground->Path.Num() == 2 && Ground->Nav.Costs.Num() == 2 && Ground->Nav.Areas.Num() == 129, TEXT("a path over it is found, and what it costs is shown"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d faces, %d merged, top %s, floor %s, edge %s, %d corners, %d %d"), Read<int32>(Rock, TEXT("Faces")), Read<int32>(Rock, TEXT("Merged")), *Read<FVector>(Rock, TEXT("Top")).ToString(),
		*Read<FVector>(Rock, TEXT("Floor")).ToString(), *Read<FVector>(Rock, TEXT("Edge")).ToString(), Read<TArray<FVector>>(Rock, TEXT("Corners")).Num(), int32(Read<EPathStatus>(Rock, TEXT("Found"))), int32(Read<EPathStatus>(Rock, TEXT("Was"))));
	Check(Read<int32>(Rock, TEXT("Faces")) == 101 && Read<FVector>(Rock, TEXT("Top")).Equals(FVector(200, 200, 90), 0.01) && Read<bool>(Rock, TEXT("Whole")) && Read<bool>(Rock, TEXT("Tangents")) && Read<bool>(Rock, TEXT("Added"))
		&& Read<FMatchMesh>(Rock, TEXT("Spare")).Vertices.IsEmpty() && Read<FMatchMesh>(Rock, TEXT("Rock")).IsValid(), TEXT("a graph makes one of a box, a grid, a ball, a post and another mesh, and says of it what C++ does"));
	Check(FMath::IsNearlyEqual(Rests[1].Z, 140, 1), TEXT("and a body rests on it once Set Mesh gives it"));
	Check(Read<EPathStatus>(Rock, TEXT("Found")) == EPathStatus::Complete && Read<EPathStatus>(Rock, TEXT("Was")) == EPathStatus::Invalid && Read<TArray<FVector>>(Rock, TEXT("Corners")).Num() == 2 && Read<int32>(Rock, TEXT("On")) >= 0
		&& Read<FVector>(Rock, TEXT("Floor")).Equals(FVector(0, 0, 90), 0.01) && Read<bool>(Rock, TEXT("Ends")) && Read<FVector>(Rock, TEXT("Edge")).Equals(FVector(200, 0, 90), 0.01), TEXT("and finds a path, the nearest ground and where it ends"));
	Match->Stop();
	for (AActor* Is : TArray<AActor*>({ Ground, Rock, Boulders[0], Boulders[1] })) Is->Destroy();
}

// An endless world around the player's ship: its chunks filled and emptied by C++ and by a graph, which each hears of one,
// and what is in them comes and goes on this machine
static void CheckChunks(UPurrMatch* Match, UWorld* World)
{
	FDrawing Reef(TEXT("BP_Reef"), ASimulatedActor::StaticClass()), Sea(TEXT("BP_Sea"), ASimulatedActor::StaticClass());
	const FEdGraphPinType Chunk = FDrawing::Type(S::PC_Struct, FMatchChunk::StaticStruct()), Int = FDrawing::Type(S::PC_Int);
	FBlueprintEditorUtils::AddMemberVariable(Reef.Blueprint, TEXT("Chunk"), Chunk);
	UClass* Reefs = Reef.Compile();
	const TPair<const TCHAR*, FEdGraphPinType> Variables[] = { { TEXT("Size"), FDrawing::Type(S::PC_Real) }, { TEXT("Linger"), Int }, { TEXT("In"), FDrawing::Type(S::PC_Struct, TBaseStructure<FIntVector>::Get()) },
		{ TEXT("Key"), FDrawing::Type(S::PC_String) }, { TEXT("Came"), Int }, { TEXT("Went"), Int } };
	for (const TPair<const TCHAR*, FEdGraphPinType>& One : Variables) FBlueprintEditorUtils::AddMemberVariable(Sea.Blueprint, One.Key, One.Value);
	Sea.Compile();
	UClass* Nodes = UPurrMatchNodes::StaticClass();
	UEdGraphNode* Last = Sea.Event(TEXT("OnSpawned"));
	const auto Do = [&](UEdGraphNode* Node) { Sea.Then(Last, Node); return Last = Node; };
	const auto Keep = [&](UEdGraphNode* From, const TCHAR* To) { UEdGraphNode* Is = Sea.Set(To); Sea.Wire(From, TEXT("ReturnValue"), Is, To); return Do(Is); };
	const auto Hear = [&](UScriptStruct* Event)
	{
		Last = Sea.Add<UK2Node_MatchEvent>([Event](UK2Node_MatchEvent* Node) { Node->Event = Event; });
		GetDefault<S>()->SplitPin(Sea.Pin(Last, TEXT("Event"), EGPD_Output));
		return Last;
	};
	const auto Count = [&](const TCHAR* Name)
	{
		UEdGraphNode* More = Sea.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Sea.Wire(Sea.Get(Name), Name, More, TEXT("A"));
		Sea.Say(More, TEXT("B"), TEXT("1"));
		Keep(More, Name);
	};
	Sea.Say(Do(Sea.Call(Nodes, TEXT("MatchSetChunkSize"))), TEXT("Centimeters"), TEXT("1000"));
	Sea.Say(Do(Sea.Call(Nodes, TEXT("MatchSetChunkLinger"))), TEXT("Ticks"), TEXT("5"));
	Keep(Sea.Call(Nodes, TEXT("MatchChunkSize")), TEXT("Size"));
	Keep(Sea.Call(Nodes, TEXT("MatchChunkLinger")), TEXT("Linger"));
	UEdGraphNode* At = Sea.Call(Nodes, TEXT("MatchChunkAt"));
	Sea.Say(At, TEXT("Location"), TEXT("2500, -10, 0"));
	Keep(At, TEXT("In"));
	UEdGraphNode* Loading = Hear(FChunkLoading::StaticStruct());
	UEdGraphNode* Spawn = Do(Sea.Call(Nodes, TEXT("MatchSpawn")));
	Sea.Choose(Spawn, TEXT("Class"), Reefs);
	UEdGraphNode* Middle = Sea.Call(Nodes, TEXT("MatchChunkCenter"));
	Sea.Wire(Loading, TEXT("Event_Chunk"), Middle, TEXT("Chunk"));
	Sea.Wire(Middle, TEXT("ReturnValue"), Spawn, TEXT("Location"));
	UEdGraphNode* Its = Do(Sea.Set(TEXT("Chunk"), Reefs));
	Sea.Wire(Spawn, TEXT("ReturnValue"), Its, TEXT("self"));
	Sea.Wire(Loading, TEXT("Event_Chunk"), Its, TEXT("Chunk"));
	UEdGraphNode* Attach = Do(Sea.Call(Nodes, TEXT("MatchAttachToChunk")));
	Sea.Wire(Spawn, TEXT("ReturnValue"), Attach, TEXT("Actor"));
	Sea.Wire(Loading, TEXT("Event_Chunk"), Attach, TEXT("Chunk"));
	Count(TEXT("Came"));
	UEdGraphNode* Unloading = Hear(FChunkUnloading::StaticStruct());
	UEdGraphNode* Named = Sea.Call(Nodes, TEXT("MatchChunkKey"));
	Sea.Wire(Unloading, TEXT("Event_Chunk"), Named, TEXT("Chunk"));
	Keep(Named, TEXT("Key"));
	Count(TEXT("Went"));

	AActor* Drawn = World->SpawnActor<AActor>(Sea.Compile());
	AWorldStreamer* Streamer = World->SpawnActor<AWorldStreamer>();
	AShip* Ship = World->SpawnActor<AShip>(FVector(500, 500, 0), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with an endless world builds"));
	const auto Those = [&](UClass* Of)
	{
		TArray<AActor*> All;
		for (TActorIterator<AActor> It(World, Of); It; ++It) All.Add(*It);
		return All;
	};
	const auto Until = [&](TFunctionRef<bool()> Done)
	{
		for (int32 Frame = 0; Frame < 200 && !Done(); Frame++) Match->Advance(1 / 60.0f);
		return Done();
	};
	Check(Until([&] { return Those(AIslet::StaticClass()).Num() == 9 && Those(Reefs).Num() == 9; }) && Streamer->Loaded == 9, TEXT("the chunks around the player's ship load, and what C++ and a graph put in each is here"));
	bool bIn = true;
	for (AActor* One : Those(AIslet::StaticClass()))
	{
		const AIslet* Islet = CastChecked<AIslet>(One);
		bIn &= Islet->Chunk.Size == 1000 && Islet->Named == Islet->Chunk.Key() && Islet->GetActorLocation().Equals(Islet->Chunk.Center(), 0.01) && Islet->Chunk.At.Z == 0 && FMath::Abs(Islet->Chunk.At.X) <= 1 && FMath::Abs(Islet->Chunk.At.Y) <= 1;
	}
	Check(bIn, TEXT("each in the middle of its own, which says its place, its size and its name on this machine as in the match"));
	Check(Read<double>(Drawn, TEXT("Size")) == 1000 && Read<int32>(Drawn, TEXT("Linger")) == 5 && Read<FIntVector>(Drawn, TEXT("In")) == FIntVector(2, -1, 0), TEXT("a graph sets how big they are and how long they're kept, and asks which a place is in"));
	Check(Until([&] { return Streamer->Gone == 3 && Those(AIslet::StaticClass()).Num() == 9; }) && Streamer->Loaded == 12 && Read<int32>(Drawn, TEXT("Came")) == 12 && Read<int32>(Drawn, TEXT("Went")) == 3
		&& Read<FString>(Drawn, TEXT("Key")).StartsWith(TEXT("chunk:-1,")), TEXT("a chunk on, three more come and the three left behind go"));
	Check(Until([&] { return Ship->Viewer->Dimension == 1 && Ship->Viewer->Radius.X == 0; }), TEXT("what the match does to the viewer is here"));
	Match->Stop();
	for (AActor* Is : TArray<AActor*>({ Drawn, Streamer, Ship })) Is->Destroy();
}

// Unreal's own math in the match: ASums works it out there, and one no match has where Unreal itself answers
static void CheckSums(UPurrMatch* Match, UWorld* World)
{
	// A Blueprint's nodes of it, each with its values and Unreal's answer
	using M = UKismetMathLibrary;
	const FString Angle = TEXT("-200"), Half = TEXT("2.5");
	const struct
	{
		const TCHAR* Node;
		TArray<TPair<const TCHAR*, FString>> Takes;
		double Want;
	} Nodes[] = {
		{ TEXT("Round"), { { TEXT("A"), Half } }, double(M::Round(2.5)) },
		{ TEXT("MapRangeClamped"), { { TEXT("Value"), Half }, { TEXT("InRangeA"), TEXT("1") }, { TEXT("InRangeB"), TEXT("2") }, { TEXT("OutRangeA"), TEXT("10") }, { TEXT("OutRangeB"), TEXT("20") } }, M::MapRangeClamped(2.5, 1, 2, 10, 20) },
		{ TEXT("MapRangeUnclamped"), { { TEXT("Value"), Half }, { TEXT("InRangeA"), TEXT("1") }, { TEXT("InRangeB"), TEXT("2") }, { TEXT("OutRangeA"), TEXT("10") }, { TEXT("OutRangeB"), TEXT("20") } }, M::MapRangeUnclamped(2.5, 1, 2, 10, 20) },
		{ TEXT("FInterpTo"), { { TEXT("Current"), Half }, { TEXT("Target"), TEXT("5") }, { TEXT("DeltaTime"), TEXT("0.1") }, { TEXT("InterpSpeed"), TEXT("3") } }, M::FInterpTo(2.5, 5, 0.1, 3) },
		{ TEXT("FInterpTo_Constant"), { { TEXT("Current"), Half }, { TEXT("Target"), TEXT("5") }, { TEXT("DeltaTime"), TEXT("0.1") }, { TEXT("InterpSpeed"), TEXT("3") } }, M::FInterpTo_Constant(2.5, 5, 0.1, 3) },
		{ TEXT("GridSnap_Float"), { { TEXT("Location"), Half }, { TEXT("GridSize"), TEXT("2") } }, M::GridSnap_Float(2.5, 2) },
		{ TEXT("ClampAngle"), { { TEXT("AngleDegrees"), Angle }, { TEXT("MinAngleDegrees"), TEXT("-45") }, { TEXT("MaxAngleDegrees"), TEXT("60") } }, M::ClampAngle(-200, -45, 60) },
		{ TEXT("NormalizeAxis"), { { TEXT("Angle"), Angle } }, M::NormalizeAxis(-200) },
		{ TEXT("ClampAxis"), { { TEXT("Angle"), Angle } }, M::ClampAxis(-200) },
		{ TEXT("SelectFloat"), { { TEXT("A"), Half }, { TEXT("B"), TEXT("7") }, { TEXT("bPickA"), TEXT("false") } }, 7 },
		{ TEXT("Vector_Distance2D"), { { TEXT("V1"), TEXT("1,2,3") }, { TEXT("V2"), TEXT("4,6,9") } }, M::Vector_Distance2D(FVector(1, 2, 3), FVector(4, 6, 9)) },
	};
	FDrawing Sheet(TEXT("BP_Sheet"), ASimulatedActor::StaticClass());
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++)
	{
		FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, *FString::Printf(TEXT("N%d"), k), FDrawing::Type(S::PC_Real));
	}
	Sheet.Compile();
	UEdGraphNode* Before = Sheet.Event(TEXT("SimulatedTick"));
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++)
	{
		const FName Kept(*FString::Printf(TEXT("N%d"), k));
		UEdGraphNode* Node = Sheet.Call(M::StaticClass(), Nodes[k].Node);
		for (const TPair<const TCHAR*, FString>& Given : Nodes[k].Takes)
		{
			Sheet.Say(Node, Given.Key, *Given.Value);
		}
		UEdGraphNode* Keep = Sheet.Set(Kept);
		Sheet.Wire(Node, TEXT("ReturnValue"), Keep, *Kept.ToString());
		Sheet.Then(Before, Keep);
		Before = Keep;
	}
	// A rotator made, scaled and broken keeps its angles, past a turn too
	FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, TEXT("Broken"), FDrawing::Type(S::PC_Real));
	Sheet.Compile();
	UEdGraphNode* Make = Sheet.Call(M::StaticClass(), TEXT("MakeRotator"));
	Sheet.Say(Make, TEXT("Yaw"), TEXT("270"));
	UEdGraphNode* Twice = Sheet.Call(M::StaticClass(), TEXT("Multiply_RotatorFloat"));
	Sheet.Wire(Make, TEXT("ReturnValue"), Twice, TEXT("A"));
	Sheet.Say(Twice, TEXT("B"), TEXT("2"));
	UEdGraphNode* Break = Sheet.Call(M::StaticClass(), TEXT("BreakRotator"));
	Sheet.Wire(Twice, TEXT("ReturnValue"), Break, TEXT("InRot"));
	UEdGraphNode* Broken = Sheet.Set(TEXT("Broken"));
	Sheet.Wire(Break, TEXT("Yaw"), Broken, TEXT("Broken"));
	Sheet.Then(Before, Broken);
	ASimulatedActor* Drawn = World->SpawnActor<ASimulatedActor>(Sheet.Compile());

	// What's shorter than a Normalize's Tolerance, and two Bytes added up and used at once: Unreal's own machine runs it too
	FFlowDrawing Short(TEXT("BP_Short"), ASimulatedActor::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Short.Blueprint, TEXT("Way"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()), TEXT("0.1,0.05,0"));
	FBlueprintEditorUtils::AddMemberVariable(Short.Blueprint, TEXT("Flat"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector2D>::Get()), TEXT("(X=0.1,Y=0.05)"));
	FBlueprintEditorUtils::AddMemberVariable(Short.Blueprint, TEXT("Turn"), FDrawing::Type(S::PC_Struct, TBaseStructure<FQuat>::Get()), TEXT("(X=0.1,Y=0,Z=0,W=0.1)"));
	const struct
	{
		const TCHAR* Node;
		const TCHAR* Of;
		const TCHAR* Pin;
		const TCHAR* Size; // Of what it gives, or of what it changed
	} Units[] = {
		{ TEXT("Normal"), TEXT("Way"), TEXT("A"), TEXT("VSize") },
		{ TEXT("Vector_Normal2D"), TEXT("Way"), TEXT("A"), TEXT("VSize") },
		{ TEXT("NormalSafe2D"), TEXT("Flat"), TEXT("A"), TEXT("VSize2D") },
		{ TEXT("Quat_Normalized"), TEXT("Turn"), TEXT("Q"), TEXT("Quat_GetAngle") },
		{ TEXT("Vector_Normalize"), TEXT("Way"), TEXT("A"), TEXT("VSize") },
		{ TEXT("Normalize2D"), TEXT("Flat"), TEXT("A"), TEXT("VSize2D") },
		{ TEXT("Quat_Normalize"), TEXT("Turn"), TEXT("Q"), TEXT("Quat_GetAngle") },
	};
	const TCHAR* Bytes[] = { TEXT("Subtract_ByteByte"), TEXT("Add_ByteByte"), TEXT("Multiply_ByteByte") };
	for (const auto& Is : Units)
	{
		FBlueprintEditorUtils::AddMemberVariable(Short.Blueprint, Is.Node, FDrawing::Type(S::PC_Real), TEXT("9"));
	}
	for (const TCHAR* Name : Bytes)
	{
		FBlueprintEditorUtils::AddMemberVariable(Short.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	Short.Compile();
	Short.From(Short.Event(TEXT("OnSpawned")));
	for (const auto& Is : Units)
	{
		UEdGraphNode* Node = Short.Call(M::StaticClass(), Is.Node);
		Short.Wire(Short.Get(Is.Of), Is.Of, Node, Is.Pin);
		Short.Say(Node, TEXT("Tolerance"), TEXT("0.25"));
		UEdGraphNode* Size = Short.Call(M::StaticClass(), Is.Size);
		const bool bGives = Node->FindPin(S::PN_ReturnValue) != nullptr;
		if (!bGives)
		{
			Short.Do(Node);
		}
		Short.Wire(bGives ? Node : Short.Get(Is.Of), bGives ? TEXT("ReturnValue") : Is.Of, Size, Is.Pin);
		Short.Keep(Is.Node, Size);
	}
	for (const TCHAR* Name : Bytes)
	{
		UEdGraphNode* Adds = Short.Call(M::StaticClass(), Name);
		Short.Say(Adds, TEXT("A"), Name[0] == 'S' ? TEXT("5") : TEXT("250"));
		Short.Say(Adds, TEXT("B"), TEXT("14"));
		Short.Keep(Name, Adds);
	}
	UClass* Shorts = Short.Compile();
	AActor* Unreals = World->SpawnActor<AActor>(Shorts);
	Unreals->ProcessEvent(Unreals->FindFunctionChecked(TEXT("OnSpawned")), nullptr);
	TArray<double> Wants;
	for (const auto& Is : Units) Wants.Add(Read<double>(Unreals, Is.Node));
	for (const TCHAR* Name : Bytes) Wants.Add(Read<int32>(Unreals, Name));
	Unreals->Destroy(); // The match would show its own on it
	AActor* Shown = World->SpawnActor<AActor>(Shorts);

	ASums* One = World->SpawnActor<ASums>();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code does sums builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 5; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	ASums* Own = NewObject<ASums>();
	Own->Work();
	int32 Off = 0;
	auto Say = [&Off](const TCHAR* Which, int32 At, const FString& Got, const FString& Want)
	{
		if (Off++ < 20)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s %d is %s, and Unreal's %s"), Which, At, *Got, *Want);
		}
	};
	for (int32 k = 0; k < Own->Numbers.Num(); k++)
	{
		const float Got = One->Numbers.IsValidIndex(k) ? One->Numbers[k] : 1e9f;
		if (!FMath::IsNearlyEqual(Got, Own->Numbers[k], 0.002f)) Say(TEXT("number"), k, FString::SanitizeFloat(Got), FString::SanitizeFloat(Own->Numbers[k]));
	}
	for (int32 k = 0; k < Own->Wholes.Num(); k++)
	{
		const int32 Got = One->Wholes.IsValidIndex(k) ? One->Wholes[k] : MAX_int32;
		if (Got != Own->Wholes[k]) Say(TEXT("whole"), k, FString::FromInt(Got), FString::FromInt(Own->Wholes[k]));
	}
	for (int32 k = 0; k < Own->Places.Num(); k++)
	{
		const FVector Got = One->Places.IsValidIndex(k) ? One->Places[k] : FVector(1e9);
		if (!Got.Equals(Own->Places[k], 0.002)) Say(TEXT("place"), k, Got.ToString(), Own->Places[k].ToString());
	}
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++)
	{
		const double Got = FindFProperty<FDoubleProperty>(Drawn->GetClass(), *FString::Printf(TEXT("N%d"), k))->GetPropertyValue_InContainer(Drawn);
		if (!FMath::IsNearlyEqual(Got, Nodes[k].Want, 0.002)) Say(Nodes[k].Node, k, FString::SanitizeFloat(Got), FString::SanitizeFloat(Nodes[k].Want));
	}
	for (int32 k = 0; k < Wants.Num(); k++)
	{
		const TCHAR* Name = k < UE_ARRAY_COUNT(Units) ? Units[k].Node : Bytes[k - UE_ARRAY_COUNT(Units)];
		const double Got = k < UE_ARRAY_COUNT(Units) ? Read<double>(Shown, Name) : Read<int32>(Shown, Name);
		if (!FMath::IsNearlyEqual(Got, Wants[k], 0.002)) Say(Name, k, FString::SanitizeFloat(Got), FString::SanitizeFloat(Wants[k]));
	}
	Check(Wants[0] == 0 && Wants[4] > 0.1 && Wants[5] == 0 && Wants[7] == 247, TEXT("a Tolerance is kept to, and Bytes go round at 256"));
	Shown->Destroy();
	Check(Read<double>(Drawn, TEXT("Broken")) == 540, TEXT("a Blueprint's Break Rotator gives the angles it was made of"));
	Check(One->Rate == FRotator(0, 540, 0) && One->Look.Equals(Own->Look, 0.002), TEXT("a rotator is shown on its Actor as the match has it, more than a turn too"));
	Drawn->Destroy();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d of %d sums aren't Unreal's"), Off, Own->Numbers.Num() + Own->Wholes.Num() + Own->Places.Num());
	Check(Off == 0 && Own->Numbers.Num() > 100, TEXT("Unreal's math has Unreal's answers in the match"));
	Match->Stop();
	One->Destroy();
}

// A number that rounds to 0 has no '-' in the match's text (docs/pages/text.md)
static FString Unsigned(const FString& Text)
{
	FString Out;
	for (int32 i = 0; i < Text.Len(); i++)
	{
		int32 End = i + 1;
		bool bZero = false;
		while (Text[i] == TEXT('-') && End < Text.Len() && (Text[End] == TEXT('0') || Text[End] == TEXT('.')))
		{
			bZero |= Text[End++] == TEXT('0');
		}
		if (!bZero || (End < Text.Len() && FChar::IsDigit(Text[End]))) Out.AppendChar(Text[i]);
	}
	return Out;
}

// An Actor whose Work writes what it does into Said: each line the match writes, beside what Unreal's own run of it does
template <typename T> static void CheckSaid(UPurrMatch* Match, UWorld* World, int32 Least, const TCHAR* What, TFunctionRef<void(T*)> Ready)
{
	T* One = World->SpawnActor<T>();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), *FString::Printf(TEXT("%s: it builds"), What));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 5; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	T* Own = NewObject<T>();
	Ready(Own);
	Own->Work();
	int32 Off = 0;
	for (int32 k = 0; k < FMath::Max(Own->Said.Num(), One->Said.Num()); k++)
	{
		const FString Got = One->Said.IsValidIndex(k) ? One->Said[k] : TEXT("nothing"), Want = Own->Said.IsValidIndex(k) ? Unsigned(Own->Said[k]) : TEXT("nothing");
		if (!Got.Equals(Want, ESearchCase::CaseSensitive) && Off++ < 20)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      line %d is '%s', and Unreal's '%s'"), k, *Got, *Want);
		}
	}
	if (Own->Said.Num() < Least)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      it says %d lines, of %d"), Own->Said.Num(), Least);
	}
	Check(Off == 0 && Own->Said.Num() >= Least, What);
	Match->Stop();
	One->Destroy();
}

// Unreal's own text in the match: AScribe writes it there, and one no match has where Unreal itself answers. Then a
// Blueprint's String nodes, each beside what Unreal's own function gives, Split's two outputs and the switches by text and number
static void CheckStrings(UPurrMatch* Match, UWorld* World)
{
	using K = UKismetStringLibrary;
	const FString Path = TEXT("Maps/Arena/Red.umap");
	const TCHAR* const Bool = TEXT("Conv_BoolToString"), *const Int = TEXT("Conv_IntToString"), *const Array = TEXT("JoinStringArray");
	auto Says = [](bool bIt) { return bIt ? FString(TEXT("true")) : FString(TEXT("false")); };
	const struct
	{
		const TCHAR* Node;
		TArray<TPair<const TCHAR*, FString>> Takes;
		FString Want;
		const TCHAR* Through = nullptr; // What makes text of what it gives
	} Nodes[] = {
		{ TEXT("Conv_DoubleToString"), { { TEXT("InDouble"), TEXT("2.5") } }, K::Conv_DoubleToString(2.5) },
		{ TEXT("BuildString_Double"), { { TEXT("AppendTo"), TEXT("a") }, { TEXT("Prefix"), TEXT("b") }, { TEXT("InDouble"), TEXT("3") }, { TEXT("Suffix"), TEXT("c") } }, K::BuildString_Double(TEXT("a"), TEXT("b"), 3, TEXT("c")) },
		{ TEXT("BuildString_Bool"), { { TEXT("AppendTo"), TEXT("a") }, { TEXT("InBool"), TEXT("true") } }, K::BuildString_Bool(TEXT("a"), FString(), true, FString()) },
		{ TEXT("Conv_StringToInt"), { { TEXT("InString"), TEXT("42 apples") } }, FString::FromInt(K::Conv_StringToInt(TEXT("42 apples"))), Int },
		{ TEXT("EqualEqual_StrStr"), { { TEXT("A"), TEXT("Red") }, { TEXT("B"), TEXT("red") } }, Says(K::EqualEqual_StrStr(TEXT("Red"), TEXT("red"))), Bool },
		{ TEXT("EqualEqual_StriStri"), { { TEXT("A"), TEXT("Red") }, { TEXT("B"), TEXT("red") } }, Says(K::EqualEqual_StriStri(TEXT("Red"), TEXT("red"))), Bool },
		{ TEXT("NotEqual_StriStri"), { { TEXT("A"), TEXT("Red") }, { TEXT("B"), TEXT("red") } }, Says(K::NotEqual_StriStri(TEXT("Red"), TEXT("red"))), Bool },
		{ TEXT("GetSubstring"), { { TEXT("SourceString"), Path }, { TEXT("StartIndex"), TEXT("5") }, { TEXT("Length"), TEXT("5") } }, K::GetSubstring(Path, 5, 5) },
		{ TEXT("FindSubstring"), { { TEXT("SearchIn"), Path }, { TEXT("Substring"), TEXT("A") }, { TEXT("bUseCase"), TEXT("true") }, { TEXT("bSearchFromEnd"), TEXT("true") } }, FString::FromInt(K::FindSubstring(Path, TEXT("A"), true, true)), Int },
		{ TEXT("Contains"), { { TEXT("SearchIn"), Path }, { TEXT("Substring"), TEXT("RED") } }, Says(K::Contains(Path, TEXT("RED"))), Bool },
		{ TEXT("GetCharacterAsNumber"), { { TEXT("SourceString"), Path }, { TEXT("Index"), TEXT("1") } }, FString::FromInt(K::GetCharacterAsNumber(Path, 1)), Int },
		{ TEXT("ParseIntoArray"), { { TEXT("SourceString"), Path }, { TEXT("Delimiter"), TEXT("/") } }, FString::Join(K::ParseIntoArray(Path, TEXT("/")), TEXT(" ")), Array },
		{ TEXT("GetCharacterArrayFromString"), { { TEXT("SourceString"), TEXT("abc") } }, FString::Join(K::GetCharacterArrayFromString(TEXT("abc")), TEXT(" ")), Array },
		{ TEXT("LeftPad"), { { TEXT("SourceString"), TEXT("ab") }, { TEXT("ChCount"), TEXT("5") } }, K::LeftPad(TEXT("ab"), 5) },
		{ TEXT("StartsWith"), { { TEXT("SourceString"), Path }, { TEXT("InPrefix"), TEXT("maps") }, { TEXT("SearchCase"), TEXT("CaseSensitive") } }, Says(K::StartsWith(Path, TEXT("maps"), ESearchCase::CaseSensitive)), Bool },
		{ TEXT("EndsWith"), { { TEXT("SourceString"), Path }, { TEXT("InSuffix"), TEXT(".UMAP") } }, Says(K::EndsWith(Path, TEXT(".UMAP"))), Bool },
		{ TEXT("MatchesWildcard"), { { TEXT("SourceString"), Path }, { TEXT("Wildcard"), TEXT("maps/*.um?p") } }, Says(K::MatchesWildcard(Path, TEXT("maps/*.um?p"))), Bool },
		{ TEXT("Trim"), { { TEXT("SourceString"), TEXT("  ab ") } }, K::Trim(TEXT("  ab ")) },
		{ TEXT("Replace"), { { TEXT("SourceString"), Path }, { TEXT("From"), TEXT("R") }, { TEXT("To"), TEXT("_") } }, K::Replace(Path, TEXT("R"), TEXT("_")) },
		{ TEXT("RightChop"), { { TEXT("SourceString"), Path }, { TEXT("Count"), TEXT("5") } }, K::RightChop(Path, 5) },
		{ TEXT("TimeSecondsToString"), { { TEXT("InSeconds"), TEXT("65.5") } }, K::TimeSecondsToString(65.5f) },
	};
	FDrawing Sheet(TEXT("BP_Letters"), ASimulatedActor::StaticClass());
	const FEdGraphPinType Text = FDrawing::Type(S::PC_String), Whole = FDrawing::Type(S::PC_Int);
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++)
	{
		FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, *FString::Printf(TEXT("T%d"), k), Text);
	}
	FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, TEXT("Pair"), Text, TEXT("Key=Value"));
	FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, TEXT("Key"), Text);
	FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, TEXT("Value"), Text);
	FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, TEXT("Swapped"), Whole);
	for (const TCHAR* Name : { TEXT("Word"), TEXT("Number"), TEXT("Other") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Name, Whole);
	}
	Sheet.Compile();
	UEdGraphNode* Before = Sheet.Event(TEXT("SimulatedTick"));
	auto Next = [&Sheet, &Before](UEdGraphNode* Node) { Sheet.Then(Before, Node); return Before = Node; };
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++)
	{
		const FName Kept(*FString::Printf(TEXT("T%d"), k));
		UEdGraphNode* Node = Sheet.Call(K::StaticClass(), Nodes[k].Node);
		for (const TPair<const TCHAR*, FString>& Given : Nodes[k].Takes)
		{
			Sheet.Say(Node, Given.Key, *Given.Value);
		}
		if (Nodes[k].Through)
		{
			UEdGraphNode* Made = Sheet.Call(K::StaticClass(), Nodes[k].Through);
			Sheet.Wire(Node, TEXT("ReturnValue"), Made, Nodes[k].Through == Bool ? TEXT("InBool") : Nodes[k].Through == Int ? TEXT("InInt") : TEXT("SourceArray"));
			Node = Made;
		}
		Sheet.Wire(Node, TEXT("ReturnValue"), Next(Sheet.Set(Kept)), *Kept.ToString());
	}
	// Split gives two, and what's read of it later is by what it's then given. Replace Inline changes the variable it's wired to
	UEdGraphNode* Split = Sheet.Call(K::StaticClass(), TEXT("Split"));
	Sheet.Wire(Sheet.Get(TEXT("Pair")), TEXT("Pair"), Split, TEXT("SourceString"));
	Sheet.Say(Split, TEXT("InStr"), TEXT("="));
	Sheet.Wire(Split, TEXT("LeftS"), Next(Sheet.Set(TEXT("Key"))), TEXT("Key"));
	UEdGraphNode* Swap = Sheet.Call(K::StaticClass(), TEXT("ReplaceInline"));
	Sheet.Wire(Sheet.Get(TEXT("Pair")), TEXT("Pair"), Swap, TEXT("SourceString"));
	Sheet.Say(Swap, TEXT("SearchText"), TEXT("value"));
	Sheet.Say(Swap, TEXT("ReplacementText"), TEXT("Changed"));
	Next(Swap);
	Sheet.Wire(Swap, TEXT("ReturnValue"), Next(Sheet.Set(TEXT("Swapped"))), TEXT("Swapped"));
	Sheet.Wire(Split, TEXT("RightS"), Next(Sheet.Set(TEXT("Value"))), TEXT("Value"));
	// Which way each goes: by text whatever its case, by a number, and past them all by Default
	auto Sets = [&Sheet](const TCHAR* Name, const TCHAR* To)
	{
		UEdGraphNode* Set = Sheet.Set(Name);
		Sheet.Say(Set, Name, To);
		return Set;
	};
	UEdGraphNode* ByWord = Next(Sheet.Add<UK2Node_SwitchString>([](UK2Node_SwitchString* Node) { Node->PinNames = { TEXT("pair"), TEXT("KEY") }; }));
	Sheet.Wire(Sheet.Get(TEXT("Key")), TEXT("Key"), ByWord, TEXT("Selection"));
	Sheet.Then(ByWord, Sets(TEXT("Word"), TEXT("1")), TEXT("pair"));
	UEdGraphNode* Found = Sets(TEXT("Word"), TEXT("2"));
	Sheet.Then(ByWord, Found, TEXT("KEY"));
	Sheet.Then(ByWord, Sets(TEXT("Word"), TEXT("3")), TEXT("Default"));
	Before = Found;
	for (const TCHAR* Name : { TEXT("Number"), TEXT("Other") })
	{
		UK2Node_SwitchInteger* ByNumber = Sheet.Add<UK2Node_SwitchInteger>([](UK2Node_SwitchInteger*) {});
		Next(ByNumber);
		ByNumber->AddPinToSwitchNode();
		ByNumber->AddPinToSwitchNode();
		Sheet.Say(ByNumber, TEXT("Selection"), Name[0] == 'N' ? TEXT("1") : TEXT("8"));
		UEdGraphNode* One = Sets(Name, TEXT("10"));
		Sheet.Then(ByNumber, One, TEXT("1"));
		UEdGraphNode* Rest = Sets(Name, TEXT("20"));
		Sheet.Then(ByNumber, Rest, TEXT("Default"));
		Before = Name[0] == 'N' ? One : Rest;
	}
	ASimulatedActor* Drawn = World->SpawnActor<ASimulatedActor>(Sheet.Compile());

	AScribe* One = World->SpawnActor<AScribe>();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code writes text builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 5; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	AScribe* Own = NewObject<AScribe>();
	Own->Work();
	int32 Off = 0;
	auto Compare = [&Off](const FString& What, const FString& Got, const FString& Want)
	{
		if (!Got.Equals(Want, ESearchCase::CaseSensitive) && Off++ < 20)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s is '%s', and Unreal's '%s'"), *What, *Got, *Want);
		}
	};
	for (int32 k = 0; k < Own->Said.Num(); k++)
	{
		Compare(FString::Printf(TEXT("line %d"), k), One->Said.IsValidIndex(k) ? One->Said[k] : FString(TEXT("nothing")), Own->Said[k]);
	}
	Compare(TEXT("the line it changed"), One->Line, Own->Line);
	Check(Off == 0 && Own->Said.Num() > 80 && One->Said.Num() == Own->Said.Num(), TEXT("text is written, read and changed in the match as Unreal does it"));
	Off = 0;
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++)
	{
		Compare(Nodes[k].Node, Read<FString>(Drawn, *FString::Printf(TEXT("T%d"), k)), Nodes[k].Want);
	}
	Check(Off == 0, TEXT("a Blueprint's String nodes give what Unreal's do"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s to %s, %d swapped, ways %d %d %d"), *Read<FString>(Drawn, TEXT("Key")), *Read<FString>(Drawn, TEXT("Value")),
		Read<int32>(Drawn, TEXT("Swapped")), Read<int32>(Drawn, TEXT("Word")), Read<int32>(Drawn, TEXT("Number")), Read<int32>(Drawn, TEXT("Other")));
	Check(Read<FString>(Drawn, TEXT("Key")) == TEXT("Key") && Read<FString>(Drawn, TEXT("Value")) == TEXT("Changed"), TEXT("Split gives both sides, each as its text is when it's read"));
	Check(Read<int32>(Drawn, TEXT("Word")) == 2 && Read<int32>(Drawn, TEXT("Number")) == 10 && Read<int32>(Drawn, TEXT("Other")) == 20, TEXT("Switch on String and Switch on Int go the way Unreal's do"));
	Match->Stop();
	Drawn->Destroy();
	One->Destroy();
}

// Select by a number and by an enum, past its options too: what the match picks is what Unreal's own graph picks
static void CheckSelects(UPurrMatch* Match, UWorld* World)
{
	FDrawing Sheet(TEXT("BP_Selects"), ASimulatedActor::StaticClass());
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	const TCHAR* Indexes[] = { TEXT("At"), TEXT("Far"), TEXT("Low") };
	const TCHAR* Starts[] = { TEXT("2"), TEXT("5"), TEXT("-1") };
	for (int32 k = 0; k < UE_ARRAY_COUNT(Indexes); k++)
	{
		FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Indexes[k], Int, Starts[k]);
		FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, *(FString(TEXT("By")) + Indexes[k]), Int, TEXT("99")); // So a 0 was set
	}
	FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, TEXT("Step"), FDrawing::Type(S::PC_Byte, StaticEnum<EStep>()), TEXT("Last"));
	FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, TEXT("ByStep"), Int);
	for (const TCHAR* Name : { TEXT("StepAt"), TEXT("StepFar") }) // Enums picked, starting other than what they're set to
	{
		FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Name, FDrawing::Type(S::PC_Byte, StaticEnum<EStep>()), TEXT("Second"));
	}
	Sheet.Compile();
	UEdGraphNode* Before = Sheet.Event(TEXT("SimulatedTick"));
	auto Pick = [&](const TCHAR* Index, const TCHAR* Into, UEnum* Enum, TArray<FString> Values = {})
	{
		UK2Node_Select* Select = Sheet.Add<UK2Node_Select>([](UK2Node_Select*) {});
		UEdGraphNode* Keep = Sheet.Set(Into);
		Sheet.Wire(Select, TEXT("ReturnValue"), Keep, Into);
		Sheet.Wire(Sheet.Get(Index), Index, Select, TEXT("Index"));
		if (Enum)
		{
			Select->SetEnum(Enum, true); // As the editor does when an enum is wired to Index
			Select->ReconstructNode();
		}
		else
		{
			Select->AddInputPin();
		}
		TArray<UEdGraphPin*> Options;
		Select->GetOptionPins(Options);
		for (int32 k = 0; k < Options.Num(); k++)
		{
			GetDefault<S>()->TrySetDefaultValue(*Options[k], Values.IsValidIndex(k) ? Values[k] : FString::FromInt((k + 1) * 10));
		}
		Sheet.Then(Before, Keep);
		Before = Keep;
	};
	for (const TCHAR* Index : Indexes)
	{
		Pick(Index, *(FString(TEXT("By")) + Index), nullptr);
	}
	Pick(TEXT("Step"), TEXT("ByStep"), StaticEnum<EStep>());
	Pick(TEXT("At"), TEXT("StepAt"), nullptr, { TEXT("Second"), TEXT("First"), TEXT("Last") });
	Pick(TEXT("Far"), TEXT("StepFar"), nullptr, { TEXT("Second"), TEXT("Last"), TEXT("Last") });
	UClass* Class = Sheet.Compile();

	// Unreal's own: the graph run by Blueprint's virtual machine, with no match
	const TCHAR* Names[] = { TEXT("ByAt"), TEXT("ByFar"), TEXT("ByLow"), TEXT("ByStep"), TEXT("StepAt"), TEXT("StepFar") };
	auto Value = [](const AActor* Of, const TCHAR* Name) { return FString(Name).StartsWith(TEXT("Step")) ? int32(Read<uint8>(Of, Name)) : Read<int32>(Of, Name); };
	TMap<FString, int32> Unreals;
	AActor* Own = World->SpawnActor<AActor>(Class);
	Own->ProcessEvent(Own->FindFunctionChecked(TEXT("SimulatedTick")), nullptr);
	for (const TCHAR* Name : Names)
	{
		Unreals.Add(Name, Value(Own, Name));
	}
	Own->Destroy(); // The match would show its own on it
	AActor* Drawn = World->SpawnActor<AActor>(Class);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph of Selects by a number and an enum builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 3; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	bool bSame = true;
	for (const TCHAR* Name : Names)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      select %s is %d, and Unreal's %d"), Name, Value(Drawn, Name), Unreals[Name]);
		bSame &= Value(Drawn, Name) == Unreals[Name];
	}
	Check(bSame && Unreals[TEXT("ByAt")] == 30 && Unreals[TEXT("ByFar")] == 0, TEXT("Select by a number and by an enum picks what Unreal's picks, past its options too"));
	Check(Unreals[TEXT("StepAt")] == int32(EStep::Last) && Unreals[TEXT("StepFar")] == int32(EStep::First), TEXT("and one that picks an enum, past its options its entry of 0"));
	Match->Stop();
	Drawn->Destroy();
}

// A function's local array, map and array of text that start with items, as its Details give them
static void CheckLocals(UPurrMatch* Match, UWorld* World)
{
	FDrawing Sheet(TEXT("BP_Locals"), ASimulatedActor::StaticClass());
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, TEXT("Got"), Int, TEXT("99"));
	Sheet.Compile();

	// int Tally() { return Items.Num() + Scores["b"] + 100 * Names.Find("y z"); }
	UEdGraph* Events = Sheet.Graph;
	UEdGraph* Tally = FBlueprintEditorUtils::CreateNewGraph(Sheet.Blueprint, TEXT("Tally"), UEdGraph::StaticClass(), S::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UFunction>(Sheet.Blueprint, Tally, true, nullptr);
	Sheet.Graph = Tally;
	FEdGraphPinType Map = FDrawing::Type(S::PC_String, nullptr, EPinContainerType::Map);
	Map.PinValueType.TerminalCategory = S::PC_Int;
	FBlueprintEditorUtils::AddLocalVariable(Sheet.Blueprint, Tally, TEXT("Items"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array), TEXT("(4,5,6)"));
	FBlueprintEditorUtils::AddLocalVariable(Sheet.Blueprint, Tally, TEXT("Scores"), Map, TEXT("((\"a\", 10),(\"b\", 20))"));
	FBlueprintEditorUtils::AddLocalVariable(Sheet.Blueprint, Tally, TEXT("Names"), FDrawing::Type(S::PC_String, nullptr, EPinContainerType::Array), TEXT("(\"x\",\"y z\")"));
	auto Local = [&](const TCHAR* Name)
	{
		const FGuid Guid = FBlueprintEditorUtils::FindLocalVariableGuidByName(Sheet.Blueprint, Tally, Name);
		return Sheet.Add<UK2Node_VariableGet>([&](UK2Node_VariableGet* Node) { Node->VariableReference.SetLocalMember(Name, Tally->GetName(), Guid); });
	};
	TArray<UK2Node_FunctionEntry*> Entry;
	Tally->GetNodesOfClass(Entry);
	UK2Node_FunctionResult* Result = Sheet.Add<UK2Node_FunctionResult>([](UK2Node_FunctionResult*) {});
	Result->CreateUserDefinedPin(TEXT("Sum"), Int, EGPD_Input);
	UEdGraphNode* Length = Sheet.Array(TEXT("Array_Length"));
	Sheet.Wire(Local(TEXT("Items")), TEXT("Items"), Length, TEXT("TargetArray"));
	UEdGraphNode* Find = Sheet.Call(UBlueprintMapLibrary::StaticClass(), TEXT("Map_Find"));
	Sheet.Wire(Local(TEXT("Scores")), TEXT("Scores"), Find, TEXT("TargetMap"));
	Sheet.Say(Find, TEXT("Key"), TEXT("b"));
	UEdGraphNode* Where = Sheet.Array(TEXT("Array_Find"));
	Sheet.Wire(Local(TEXT("Names")), TEXT("Names"), Where, TEXT("TargetArray"));
	Sheet.Say(Where, TEXT("ItemToFind"), TEXT("y z"));
	UEdGraphNode* Hundred = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Multiply_IntInt"));
	Sheet.Wire(Where, TEXT("ReturnValue"), Hundred, TEXT("A"));
	Sheet.Say(Hundred, TEXT("B"), TEXT("100"));
	UEdGraphNode* First = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Sheet.Wire(Length, TEXT("ReturnValue"), First, TEXT("A"));
	Sheet.Wire(Find, TEXT("Value"), First, TEXT("B"));
	UEdGraphNode* Both = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Sheet.Wire(First, TEXT("ReturnValue"), Both, TEXT("A"));
	Sheet.Wire(Hundred, TEXT("ReturnValue"), Both, TEXT("B"));
	Sheet.Wire(Both, TEXT("ReturnValue"), Result, TEXT("Sum"));
	Sheet.Then(Entry[0], Result);
	Sheet.Graph = Events;
	UClass* Class = Sheet.Compile();
	UEdGraphNode* Call = Sheet.Call(Class, TEXT("Tally"));
	UEdGraphNode* Keep = Sheet.Set(TEXT("Got"));
	Sheet.Wire(Call, TEXT("Sum"), Keep, TEXT("Got"));
	Sheet.Then(Sheet.Event(TEXT("SimulatedTick")), Call);
	Sheet.Then(Call, Keep);
	Class = Sheet.Compile();

	AActor* Own = World->SpawnActor<AActor>(Class);
	Own->ProcessEvent(Own->FindFunctionChecked(TEXT("SimulatedTick")), nullptr);
	const int32 Unreals = Read<int32>(Own, TEXT("Got"));
	Own->Destroy(); // The match would show its own on it
	AActor* Drawn = World->SpawnActor<AActor>(Class);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a function whose local containers start with items builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 3; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      locals give %d, and Unreal's %d"), Read<int32>(Drawn, TEXT("Got")), Unreals);
	Check(Read<int32>(Drawn, TEXT("Got")) == Unreals && Unreals == 123, TEXT("a function's local array, map and text start with the items its Details give"));
	Match->Stop();
	Drawn->Destroy();
}

// A function with two outputs and two Return Nodes, called twice, against Blueprint's own virtual machine
static void CheckOutputs(UPurrMatch* Match, UWorld* World)
{
	FDrawing Sheet(TEXT("BP_Outputs"), ABase::StaticClass());
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	for (const TCHAR* Name : { TEXT("GotHalf"), TEXT("GotRest"), TEXT("GotBig"), TEXT("GotNative"), TEXT("GotPure"), TEXT("GotPureRest") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Name, Int, TEXT("99"));
	}
	Sheet.Compile();

	// void Split(int32 Of, int32& Half, int32& Rest): over 100 it's all Rest, else Half is Of / 2 and Rest what's left
	UEdGraph* Events = Sheet.Graph;
	UEdGraph* Split = FBlueprintEditorUtils::CreateNewGraph(Sheet.Blueprint, TEXT("Split"), UEdGraph::StaticClass(), S::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UFunction>(Sheet.Blueprint, Split, true, nullptr);
	Sheet.Graph = Split;
	TArray<UK2Node_FunctionEntry*> Entry;
	Split->GetNodesOfClass(Entry);
	Entry[0]->CreateUserDefinedPin(TEXT("Of"), Int, EGPD_Output);
	TArray<UK2Node_FunctionResult*> Made;
	Split->GetNodesOfClass(Made);
	UK2Node_FunctionResult* Results[2] = { Made.Num() ? Made[0] : Sheet.Add<UK2Node_FunctionResult>([](UK2Node_FunctionResult*) {}),
		Sheet.Add<UK2Node_FunctionResult>([](UK2Node_FunctionResult*) {}) };
	for (UK2Node_FunctionResult* Result : Results)
	{
		Result->CreateUserDefinedPin(TEXT("Half"), Int, EGPD_Input);
		Result->CreateUserDefinedPin(TEXT("Rest"), Int, EGPD_Input);
	}
	UEdGraphNode* If = Sheet.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	UEdGraphNode* Big = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Greater_IntInt"));
	Sheet.Wire(Entry[0], TEXT("Of"), Big, TEXT("A"));
	Sheet.Say(Big, TEXT("B"), TEXT("100"));
	Sheet.Wire(Big, TEXT("ReturnValue"), If, TEXT("Condition"));
	Sheet.Then(Entry[0], If);
	Sheet.Then(If, Results[0], TEXT("then"));
	Sheet.Say(Results[0], TEXT("Half"), TEXT("0"));
	Sheet.Wire(Entry[0], TEXT("Of"), Results[0], TEXT("Rest"));
	Sheet.Then(If, Results[1], TEXT("else"));
	UEdGraphNode* Half = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Divide_IntInt"));
	Sheet.Wire(Entry[0], TEXT("Of"), Half, TEXT("A"));
	Sheet.Say(Half, TEXT("B"), TEXT("2"));
	UEdGraphNode* Rest = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Subtract_IntInt"));
	Sheet.Wire(Entry[0], TEXT("Of"), Rest, TEXT("A"));
	Sheet.Wire(Half, TEXT("ReturnValue"), Rest, TEXT("B"));
	Sheet.Wire(Half, TEXT("ReturnValue"), Results[1], TEXT("Half"));
	Sheet.Wire(Rest, TEXT("ReturnValue"), Results[1], TEXT("Rest"));
	Sheet.Graph = Events;
	UClass* Class = Sheet.Compile();

	// Split(9) into GotHalf and GotRest, then Split(150)'s Rest into GotBig
	UEdGraphNode* Small = Sheet.Call(Class, TEXT("Split"));
	Sheet.Say(Small, TEXT("Of"), TEXT("9"));
	UEdGraphNode* Large = Sheet.Call(Class, TEXT("Split"));
	Sheet.Say(Large, TEXT("Of"), TEXT("150"));
	// ...and the C++ ABase::Halves(7, Half, Rest)'s Rest into GotNative
	UEdGraphNode* Native = Sheet.Call(ABase::StaticClass(), TEXT("Halves"));
	Sheet.Say(Native, TEXT("Of"), TEXT("7"));
	UEdGraphNode* Sets[4] = { Sheet.Set(TEXT("GotHalf")), Sheet.Set(TEXT("GotRest")), Sheet.Set(TEXT("GotBig")), Sheet.Set(TEXT("GotNative")) };
	Sheet.Wire(Small, TEXT("Half"), Sets[0], TEXT("GotHalf"));
	Sheet.Wire(Small, TEXT("Rest"), Sets[1], TEXT("GotRest"));
	Sheet.Wire(Large, TEXT("Rest"), Sets[2], TEXT("GotBig"));
	Sheet.Wire(Native, TEXT("Rest"), Sets[3], TEXT("GotNative"));
	Sheet.Then(Sheet.Event(TEXT("SimulatedTick")), Small);
	Sheet.Then(Small, Large);
	Sheet.Then(Large, Native);
	Sheet.Then(Native, Sets[0]);
	Sheet.Then(Sets[0], Sets[1]);
	Sheet.Then(Sets[1], Sets[2]);
	Sheet.Then(Sets[2], Sets[3]);
	// ...and the const ABase::Thirds(10, Third, Rest), a pure node, both outputs into GotPure and GotPureRest
	UEdGraphNode* Pure = Sheet.Call(ABase::StaticClass(), TEXT("Thirds"));
	Sheet.Say(Pure, TEXT("Of"), TEXT("10"));
	UEdGraphNode* PureSets[2] = { Sheet.Set(TEXT("GotPure")), Sheet.Set(TEXT("GotPureRest")) };
	Sheet.Wire(Pure, TEXT("Third"), PureSets[0], TEXT("GotPure"));
	Sheet.Wire(Pure, TEXT("Rest"), PureSets[1], TEXT("GotPureRest"));
	Sheet.Then(Sets[3], PureSets[0]);
	Sheet.Then(PureSets[0], PureSets[1]);
	Class = Sheet.Compile();

	const TCHAR* Names[6] = { TEXT("GotHalf"), TEXT("GotRest"), TEXT("GotBig"), TEXT("GotNative"), TEXT("GotPure"), TEXT("GotPureRest") };
	AActor* Own = World->SpawnActor<AActor>(Class);
	Own->ProcessEvent(Own->FindFunctionChecked(TEXT("SimulatedTick")), nullptr);
	int32 Unreals[6];
	for (int32 i = 0; i < 6; i++)
	{
		Unreals[i] = Read<int32>(Own, Names[i]);
	}
	Own->Destroy(); // The match would show its own on it
	AActor* Drawn = World->SpawnActor<AActor>(Class);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a function with two outputs and two Return Nodes builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 3; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	bool bSame = true;
	for (int32 i = 0; i < 3; i++)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s is %d, and Unreal's %d"), Names[i], Read<int32>(Drawn, Names[i]), Unreals[i]);
		bSame &= Read<int32>(Drawn, Names[i]) == Unreals[i];
	}
	Check(bSame && Unreals[0] == 4 && Unreals[1] == 5 && Unreals[2] == 150, TEXT("and gives each output what Unreal's does, by either Return Node"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      GotNative is %d, and Unreal's %d"), Read<int32>(Drawn, Names[3]), Unreals[3]);
	Check(Read<int32>(Drawn, Names[3]) == Unreals[3] && Unreals[3] == 4, TEXT("and a C++ method's reference outputs are a Blueprint's too"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      GotPure is %d and GotPureRest %d, and Unreal's %d and %d"), Read<int32>(Drawn, Names[4]),
		Read<int32>(Drawn, Names[5]), Unreals[4], Unreals[5]);
	Check(Read<int32>(Drawn, Names[4]) == Unreals[4] && Read<int32>(Drawn, Names[5]) == Unreals[5] && Unreals[4] == 3 && Unreals[5] == 7,
		TEXT("and a const one's, a pure node, each output wired"));
	Match->Stop();
	Drawn->Destroy();

	// Read in a While Loop's Condition, it would run once ahead of the loop, where Blueprint runs it each time round
	UEdGraphNode* Loop = Sheet.Macro(TEXT("WhileLoop"));
	UEdGraphNode* More = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Greater_IntInt"));
	Sheet.Wire(Pure, TEXT("Third"), More, TEXT("A"));
	Sheet.Say(More, TEXT("B"), TEXT("5"));
	Sheet.Wire(More, TEXT("ReturnValue"), Loop, TEXT("Condition"));
	Sheet.Then(PureSets[1], Loop);
	Drawn = World->SpawnActor<AActor>(Sheet.Compile());
	Check(!FPurrBuild::Build(World) && Loop->bHasCompilerMessage && Loop->ErrorMsg.Contains(TEXT("each time round a loop")),
		TEXT("and one read in a loop's condition is refused on the loop, with what to do"));
	Drawn->Destroy();
}

// A Blueprint that overrides C++'s UFUNCTION(BlueprintNativeEvent)s (pick f1): one that gives a value, by a function graph,
// and one that doesn't, by an event, which C++'s Watch calls each tick
static void CheckNativeEvents(UPurrMatch* Match, UWorld* World)
{
	FDrawing Sheet(TEXT("BP_Squire"), AGuard::StaticClass());
	Sheet.Compile();
	UEdGraph* Events = Sheet.Graph;
	UEdGraph* Armor = FBlueprintEditorUtils::CreateNewGraph(Sheet.Blueprint, TEXT("Armor"), UEdGraph::StaticClass(), S::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UClass>(Sheet.Blueprint, Armor, false, AGuard::StaticClass()); // As the Override menu does
	// The graph Unreal made: Entry > Parent: Armor > Return Node, its value the parent's. Here the parent's + 8
	Sheet.Graph = Armor;
	TArray<UK2Node_CallParentFunction*> Parent;
	Armor->GetNodesOfClass(Parent);
	TArray<UK2Node_FunctionResult*> Result;
	Armor->GetNodesOfClass(Result);
	Check(Parent.Num() == 1 && Result.Num() == 1, TEXT("an override of a native event starts with its Parent node"));
	if (Parent.Num() == 1 && Result.Num() == 1)
	{
		UEdGraphNode* More = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Sheet.Wire(Parent[0], TEXT("ReturnValue"), More, TEXT("A"));
		Sheet.Say(More, TEXT("B"), TEXT("8"));
		Sheet.Wire(More, TEXT("ReturnValue"), Result[0], TEXT("ReturnValue"));
	}
	Sheet.Graph = Events;
	int32 Y = 0;
	UEdGraphNode* Keep = FKismetEditorUtilities::AddDefaultEventNode(Sheet.Blueprint, Events, TEXT("Keep"), AGuard::StaticClass(), Y);
	UEdGraphNode* Set = Sheet.Set(TEXT("Kept"));
	Sheet.Say(Set, TEXT("Kept"), TEXT("7"));
	Sheet.Then(Keep, Set);
	// Two of C++'s VIEW_CALL()s, one with a body in C++ and one without: this machine's, so its graph may do what a simulated one can't
	const auto Draw = [&](const TCHAR* Of, const TCHAR* Out, const TCHAR* Into, const FEdGraphPinType& Type)
	{
		FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Into, Type);
		Sheet.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Sheet.Blueprint, Into)].PropertyFlags |= CPF_Transient;
		Sheet.Compile();
		UEdGraphNode* Event = FKismetEditorUtilities::AddDefaultEventNode(Sheet.Blueprint, Events, Of, AGuard::StaticClass(), Y);
		UEdGraphNode* Seen = Sheet.Set(Into);
		Sheet.Wire(Event, Out, Seen, Into);
		Sheet.Then(Event, Seen);
		UEdGraphNode* Hide = Sheet.Call(AActor::StaticClass(), TEXT("SetActorHiddenInGame"));
		Sheet.Say(Hide, TEXT("bNewHidden"), TEXT("true"));
		Sheet.Then(Seen, Hide);
	};
	Draw(TEXT("Salute"), TEXT("Times"), TEXT("Bows"), FDrawing::Type(S::PC_Int));
	Draw(TEXT("Cheer"), TEXT("Word"), TEXT("Shout"), FDrawing::Type(S::PC_String));
	UClass* Class = Sheet.Compile();
	FDrawing Page(TEXT("BP_Page"), Class); // Under the Blueprint, overriding what it does
	Page.Compile();
	UEdGraphNode* Again = FKismetEditorUtilities::AddDefaultEventNode(Page.Blueprint, Page.Graph, TEXT("Keep"), AGuard::StaticClass(), Y);
	UEdGraphNode* Less = Page.Set(TEXT("Kept"));
	Page.Say(Less, TEXT("Kept"), TEXT("5"));
	Page.Then(Again, Less);

	AGuard* Own = World->SpawnActor<AGuard>(Class);
	Own->Keep(3);
	const int32 Worn = Own->Armor(), Kept = Own->Kept; // As Unreal's own virtual machine runs them
	Own->Destroy();
	AGuard* Drawn = World->SpawnActor<AGuard>(Class);
	AActor* Under = World->SpawnActor<AActor>(Page.Compile());
	AGuard* Plain = World->SpawnActor<AGuard>();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a Blueprint that overrides C++'s native events builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 6; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      worn %d kept %d ticks %d, and Unreal's %d %d"), Read<int32>(Drawn, TEXT("Worn")),
		Read<int32>(Drawn, TEXT("Kept")), Read<int32>(Drawn, TEXT("Ticks")), Worn, Kept);
	Check(Worn == 9 && Kept == 7 && Read<int32>(Drawn, TEXT("Worn")) == Worn && Read<int32>(Drawn, TEXT("Kept")) == Kept &&
		Read<int32>(Drawn, TEXT("Ticks")) >= 3, TEXT("and C++'s calls run the Blueprint's, as Unreal does"));
	Check(Read<int32>(Under, TEXT("Kept")) == 5 && Read<int32>(Under, TEXT("Worn")) == 9, TEXT("and those of a Blueprint under it, where that has its own"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      bows %d '%s' saluted %d, plain %d"), Read<int32>(Drawn, TEXT("Bows")), *Read<FString>(Drawn, TEXT("Shout")), Drawn->Saluted, Plain->Saluted);
	Check(Read<int32>(Drawn, TEXT("Bows")) == 3 && Drawn->Saluted == 0 && Read<FString>(Drawn, TEXT("Shout")) == TEXT("hail") && Drawn->IsHidden() && Plain->Saluted == 3,
		TEXT("a VIEW_CALL of C++'s plays the Blueprint's where it overrides it, and C++'s own elsewhere"));
	Match->Stop();
	for (AActor* Is : TArray<AActor*>({ Drawn, Under, Plain })) Is->Destroy();
}

// The plugin's own character movement, on a Blueprint whose graph says where to
static void CheckWalks(UPurrMatch* Match, UWorld* World)
{
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(20, 20, 1));
	FDrawing Walker(TEXT("BP_Walker"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* Parts = Walker.Blueprint->SimpleConstructionScript;
	USCS_Node* Capsule = Parts->CreateNode(UCapsuleComponent::StaticClass(), TEXT("Capsule"));
	CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCapsuleSize(34, 88);
	CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCollisionProfileName(TEXT("Pawn"));
	Parts->AddNode(Capsule);
	USCS_Node* Movement = Parts->CreateNode(UPurrCharacterMovement::StaticClass(), TEXT("Movement"));
	CastChecked<UPurrCharacterMovement>(Movement->ComponentTemplate)->MaxWalkSpeedCrouched = 240;
	Parts->AddNode(Movement);
	Walker.Compile();
	UEdGraphNode* Walk = Walker.Call(UPurrCharacterMovement::StaticClass(), TEXT("AddMovementInput"));
	Walker.Wire(Walker.Get(TEXT("Movement")), TEXT("Movement"), Walk, TEXT("self"));
	Walker.Say(Walk, TEXT("Direction"), TEXT("0,1,0"));
	Walker.Then(Walker.Event(TEXT("SimulatedTick")), Walk);
	UEdGraphNode* Crouch = Walker.Call(UPurrCharacterMovement::StaticClass(), TEXT("Crouch"));
	Walker.Wire(Walker.Get(TEXT("Movement")), TEXT("Movement"), Crouch, TEXT("self"));
	Walker.Then(Walk, Crouch);
	UClass* Class = Walker.Compile();

	ASimulatedActor* One = World->SpawnActor<ASimulatedActor>(Class, FVector(0, 0, 150), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with a walking Blueprint builds"));
	for (int32 Frame = 0; Frame < 400 && Match->GetTick() < 90; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	const UPurrCharacterMovement* Now = One->FindComponentByClass<UPurrCharacterMovement>();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      walker at %s, %s a second, on the ground %d"), *One->GetActorLocation().ToString(), *Now->Velocity.ToString(), Now->bOnGround);
	Check(Now->bOnGround && FMath::IsNearlyEqual(One->GetActorLocation().Z, 90.0, 1.0), TEXT("a Blueprint's character stands on the level's floor"));
	Check(Now->IsCrouching() && FMath::IsNearlyEqual(Now->Velocity.Y, 240.0, 1.0) && One->GetActorLocation().Y > 200, TEXT("and walks crouched as its graph and its Details say"));
	Match->Stop();
	One->Destroy();
	Floor->Destroy();
}

// Simulated components: C++ ones on C++ Actors, and both that and a Blueprint's own on a Blueprint's
static void CheckParts(UPurrMatch* Match, UWorld* World)
{
	FDrawing Mana(TEXT("BP_Mana"), USimulatedComponent::StaticClass());
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	FBlueprintEditorUtils::AddMemberVariable(Mana.Blueprint, TEXT("Left"), Int, TEXT("50"));
	FBlueprintEditorUtils::AddMemberVariable(Mana.Blueprint, TEXT("Plates Seen"), Int);
	Mana.Compile();
	// Simulated Tick: Left + 1, its Actor a step on, and what its armor has
	UEdGraphNode* Tick = Mana.Event(TEXT("SimulatedTick"));
	UEdGraphNode* Sum = Mana.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Mana.Wire(Mana.Get(TEXT("Left")), TEXT("Left"), Sum, TEXT("A"));
	Mana.Say(Sum, TEXT("B"), TEXT("1"));
	UEdGraphNode* More = Mana.Set(TEXT("Left"));
	Mana.Wire(Sum, TEXT("ReturnValue"), More, TEXT("Left"));
	Mana.Then(Tick, More);
	UEdGraphNode* Owner = Mana.Call(UActorComponent::StaticClass(), TEXT("GetOwner"));
	UEdGraphNode* Step = Mana.Call(AActor::StaticClass(), TEXT("K2_AddActorWorldOffset"));
	Mana.Wire(Owner, TEXT("ReturnValue"), Step, TEXT("self"));
	Mana.Say(Step, TEXT("DeltaLocation"), TEXT("1,0,0"));
	Mana.Then(More, Step);
	UEdGraphNode* Beside = Mana.Call(AActor::StaticClass(), TEXT("GetComponentByClass"));
	Mana.Wire(Owner, TEXT("ReturnValue"), Beside, TEXT("self"));
	Mana.Choose(Beside, TEXT("ComponentClass"), UHealth::StaticClass());
	UEdGraphNode* Hp = Mana.Add<UK2Node_VariableGet>([](UK2Node_VariableGet* Node) { Node->VariableReference.SetExternalMember(TEXT("Hp"), UHealth::StaticClass()); });
	Mana.Wire(Beside, TEXT("ReturnValue"), Hp, TEXT("self"));
	UEdGraphNode* Keep = Mana.Set(TEXT("Plates Seen"));
	Mana.Wire(Hp, TEXT("Hp"), Keep, TEXT("Plates Seen"));
	Mana.Then(Step, Keep);
	// Refill(To), a command
	UK2Node_CustomEvent* Refill = Mana.Add<UK2Node_CustomEvent>([](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = TEXT("Refill"); });
	Refill->CreateUserDefinedPin(TEXT("To"), Int, EGPD_Output);
	UEdGraphNode* Command = Mana.Add<UK2Node_MatchCommand>([](UK2Node_MatchCommand*) {});
	Mana.Then(Refill, Command);
	UEdGraphNode* Full = Mana.Set(TEXT("Left"));
	Mana.Wire(Refill, TEXT("To"), Full, TEXT("Left"));
	Mana.Then(Command, Full);
	UClass* ManaClass = Mana.Compile();

	FDrawing Caster(TEXT("BP_Caster"), AMark::StaticClass());
	USimpleConstructionScript* Made = Caster.Blueprint->SimpleConstructionScript;
	Made->AddNode(Made->CreateNode(ManaClass, TEXT("Mana Pool")));
	USCS_Node* Armor = Made->CreateNode(UArmor::StaticClass(), TEXT("Armor"));
	CastChecked<UArmor>(Armor->ComponentTemplate)->Hp = 20;
	Made->AddNode(Armor);
	FBlueprintEditorUtils::AddMemberVariable(Caster.Blueprint, TEXT("Seen"), Int);
	Caster.Compile();
	// Simulated Tick: Seen = Mana Pool's Left, and its armor's Hp 30
	UEdGraphNode* Left = Caster.Add<UK2Node_VariableGet>([ManaClass](UK2Node_VariableGet* Node) { Node->VariableReference.SetExternalMember(TEXT("Left"), ManaClass); });
	Caster.Wire(Caster.Get(TEXT("Mana Pool")), TEXT("Mana Pool"), Left, TEXT("self"));
	UEdGraphNode* Saw = Caster.Set(TEXT("Seen"));
	Caster.Wire(Left, TEXT("Left"), Saw, TEXT("Seen"));
	Caster.Then(Caster.Event(TEXT("SimulatedTick")), Saw);
	UEdGraphNode* Mend = Caster.Set(TEXT("Hp"), UHealth::StaticClass());
	Caster.Wire(Caster.Get(TEXT("Armor")), TEXT("Armor"), Mend, TEXT("self"));
	Caster.Say(Mend, TEXT("Hp"), TEXT("30"));
	Caster.Then(Saw, Mend);
	UClass* CasterClass = Caster.Compile();

	World->GetWorldSettings()->NotifyBeginPlay(); // A game mode's, which this world has none of
	AKnight* Ann = World->SpawnActor<AKnight>(FVector(0, 0, 0), FRotator::ZeroRotator);
	AKnight* Bob = World->SpawnActor<AKnight>(FVector(1000, 0, 0), FRotator::ZeroRotator);
	Ann->Foe = Bob;
	Ann->Armor->Hp = 5;
	ACounter* Counter = World->SpawnActor<ACounter>();
	Counter->Thing = CasterClass; // It spawns one
	AActor* Level = World->SpawnActor<AActor>(CasterClass, FVector(0, 500, 0), FRotator::ZeroRotator);
	auto Frames = [Match](int32 Count) { for (int32 i = 0; i < Count; i++) Match->Advance(1.0f / 60.0f); };
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with simulated components builds"));
	Ann->Armor->Hp = 0;
	Frames(8);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      Ann %d hp %d plates %d things; Bob %d hp %d things, %d flashes"), Ann->Armor->Hp, Ann->Armor->Plates, Ann->Pack->Things.Num(), Bob->Armor->Hp, Bob->Pack->Things.Num(), Bob->Armor->Flashes);
	Check(Ann->Armor->Plates == 5 && Ann->Armor->Hp >= 8 && Ann->Pack->Things == TArray<int32>({ 7 }) && Ann->Pack->Last == Bob, TEXT("a C++ component's fields are the match's, from what the level has"));
	Check(Bob->Pack->Things == TArray<int32>({ 8, 101 }) && Bob->Armor->Plates == 1, TEXT("and its own ON methods run, and reach its Actor's other components"));
	Check(Bob->Armor->Flashes == 2 && Ann->Armor->Flashes == 0, TEXT("ON(Harm, Local) runs on the component of the Actor it's said to"));
	int32 Squires = 0;
	for (TActorIterator<AKnight> Knight(World); Knight; ++Knight)
	{
		Squires += *Knight != Ann && *Knight != Bob && Knight->Armor->Plates == 1 && Knight->Armor->Hp >= 4 && Knight->Armor->Began == 1 ? 1 : 0;
	}
	Check(Squires == 1, TEXT("a spawned Actor's components have what the lines after Spawn set, before they begin to play"));
	AActor* Spawned = nullptr;
	for (TActorIterator<AActor> One(World, CasterClass); One; ++One)
	{
		Spawned = *One != Level ? *One : Spawned;
	}
	for (const AActor* One : { Level, Spawned })
	{
		const USimulatedComponent* Pool = One ? Cast<USimulatedComponent>(One->FindComponentByClass(ManaClass)) : nullptr;
		const UArmor* Its = One ? One->FindComponentByClass<UArmor>() : nullptr;
		const bool bAll = Pool && Its;
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      left %d saw %d plates %d hp %d began %d at %s"), bAll ? Read<int32>(Pool, TEXT("Left")) : -1, bAll ? Read<int32>(One, TEXT("Seen")) : -1,
			bAll ? Read<int32>(Pool, TEXT("Plates Seen")) : -1, bAll ? Its->Hp : -1, bAll ? Its->Began : -1, One ? *One->GetActorLocation().ToString() : TEXT("nowhere"));
		Check(bAll && Read<int32>(Pool, TEXT("Left")) > 51 && Read<int32>(One, TEXT("Seen")) >= Read<int32>(Pool, TEXT("Left")) - 1 && Read<int32>(Pool, TEXT("Plates Seen")) == 30 && Its->Hp == 30,
			One == Level ? TEXT("a Blueprint's own component runs its graph, and Actor and component reach each other") : TEXT("in one the match spawned too"));
		Check(bAll && (One == Level || Its->Began == 1), TEXT("whose values are there as it begins to play"));
	}
	// As the editor makes them again when something of the Actor is changed in its Details
	if (UArmor* Old = Spawned ? Spawned->FindComponentByClass<UArmor>() : nullptr)
	{
		Old->Hp = 1;
		Spawned->RerunConstructionScripts();
		Frames(2);
		const UArmor* Its = Spawned->FindComponentByClass<UArmor>();
		Check(Its && Its != Old && Its->Hp == 30, TEXT("and one Unreal made again has the match's, which hasn't changed"));
	}
	Ann->Armor->SendCommand<&UHealth::Cheat>(99);
	if (USimulatedComponent* Pool = Cast<USimulatedComponent>(Level->FindComponentByClass(ManaClass)))
	{
		int32 To = 1000;
		Pool->ProcessEvent(Pool->FindFunction(TEXT("Refill")), &To);
		Frames(8);
		Check(Read<int32>(Pool, TEXT("Left")) >= 1000, TEXT("a command of a Blueprint component is sent"));
	}
	Check(Ann->Armor->Hp == 99, TEXT("and one of a C++ component"));
	Match->Stop();
	for (AActor* One : TArray<AActor*>({ Ann, Bob, Counter, Level }))
	{
		One->Destroy();
	}
}

// Maps and sets in a graph: what its nodes do to them, and both loops
static void CheckMaps(UPurrMatch* Match, UWorld* World)
{
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int), Bool = FDrawing::Type(S::PC_Boolean);
	auto MapOf = [](FName Key)
	{
		FEdGraphPinType Type = FDrawing::Type(Key, nullptr, EPinContainerType::Map);
		Type.PinValueType.TerminalCategory = S::PC_Int;
		return Type;
	};
	FDrawing Tally(TEXT("BP_Tally"), ASimulatedActor::StaticClass());
	auto Has = [&Tally](const TCHAR* Name, const FEdGraphPinType& Type, const TCHAR* Value = TEXT("")) { FBlueprintEditorUtils::AddMemberVariable(Tally.Blueprint, Name, Type, Value); };
	Has(TEXT("Scores"), MapOf(S::PC_String), TEXT("((\"ann\", 5))"));
	Has(TEXT("Copy"), MapOf(S::PC_Int));
	for (const TCHAR* Name : { TEXT("Seen"), TEXT("Others"), TEXT("Both") })
	{
		Has(Name, FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Set));
	}
	Has(TEXT("Names"), FDrawing::Type(S::PC_String, nullptr, EPinContainerType::Array));
	Has(TEXT("Items"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	for (const TCHAR* Name : { TEXT("Total"), TEXT("Sum"), TEXT("Found"), TEXT("Count"), TEXT("Price") })
	{
		Has(Name, Int);
	}
	Has(TEXT("Went"), Bool);
	Has(TEXT("Zed"), Bool, TEXT("true"));
	Has(TEXT("Words"), FDrawing::Type(S::PC_String));
	Tally.Compile();

	UClass* Maps = UBlueprintMapLibrary::StaticClass();
	UClass* Sets = UBlueprintSetLibrary::StaticClass();
	UEdGraphNode* Last = Tally.Event(TEXT("OnSpawned"));
	auto On = [&Tally](UClass* Of, const TCHAR* Name, const TCHAR* Variable, const TCHAR* Pin)
	{
		UEdGraphNode* Node = Tally.Call(Of, Name);
		Tally.Wire(Tally.Get(Variable), Variable, Node, Pin);
		return Node;
	};
	auto Next = [&](UEdGraphNode* Node) { Tally.Then(Last, Node); return Last = Node; };
	auto Keep = [&](const TCHAR* Variable, UEdGraphNode* From, const TCHAR* Out)
	{
		UEdGraphNode* Set = Tally.Set(Variable);
		Tally.Wire(From, Out, Set, Variable);
		Next(Set);
	};
	const TPair<const TCHAR*, const TCHAR*> Given[] = { { TEXT("bo"), TEXT("2") }, { TEXT("cy"), TEXT("9") } };
	for (const TPair<const TCHAR*, const TCHAR*>& One : Given)
	{
		UEdGraphNode* Put = Next(On(Maps, TEXT("Map_Add"), TEXT("Scores"), TEXT("TargetMap")));
		Tally.Say(Put, TEXT("Key"), One.Key);
		Tally.Say(Put, TEXT("Value"), One.Value);
	}
	UEdGraphNode* Gone = Next(On(Maps, TEXT("Map_Remove"), TEXT("Scores"), TEXT("TargetMap")));
	Tally.Say(Gone, TEXT("Key"), TEXT("cy"));
	Keep(TEXT("Went"), Gone, TEXT("ReturnValue"));
	for (const TCHAR* One : { TEXT("3"), TEXT("1"), TEXT("3") })
	{
		Tally.Say(Next(On(Sets, TEXT("Set_Add"), TEXT("Seen"), TEXT("TargetSet"))), TEXT("NewItem"), One);
	}
	UEdGraphNode* List = Tally.Add<UK2Node_MakeArray>([](UK2Node_MakeArray*) {});
	UEdGraphNode* Many = Next(On(Sets, TEXT("Set_AddItems"), TEXT("Others"), TEXT("TargetSet")));
	Tally.Wire(List, TEXT("Array"), Many, TEXT("NewItems"));
	Tally.Say(List, TEXT("[0]"), TEXT("3"));
	UEdGraphNode* Meet = Next(On(Sets, TEXT("Set_Intersection"), TEXT("Seen"), TEXT("A")));
	Tally.Wire(Tally.Get(TEXT("Others")), TEXT("Others"), Meet, TEXT("B"));
	Keep(TEXT("Both"), Meet, TEXT("Result"));
	UEdGraphNode* Keys = Next(On(Maps, TEXT("Map_Keys"), TEXT("Scores"), TEXT("TargetMap")));
	Keep(TEXT("Names"), Keys, TEXT("Keys"));
	UEdGraphNode* All = Next(On(Sets, TEXT("Set_ToArray"), TEXT("Seen"), TEXT("A")));
	Keep(TEXT("Items"), All, TEXT("Result"));
	UEdGraphNode* Find = On(Maps, TEXT("Map_Find"), TEXT("Scores"), TEXT("TargetMap"));
	Tally.Say(Find, TEXT("Key"), TEXT("ann"));
	Keep(TEXT("Found"), Find, TEXT("Value"));
	UEdGraphNode* Nobody = On(Maps, TEXT("Map_Find"), TEXT("Scores"), TEXT("TargetMap"));
	Tally.Say(Nobody, TEXT("Key"), TEXT("zed"));
	Keep(TEXT("Zed"), Nobody, TEXT("ReturnValue"));
	Keep(TEXT("Count"), On(Maps, TEXT("Map_Length"), TEXT("Scores"), TEXT("TargetMap")), TEXT("ReturnValue"));
	// ...and by both of its outputs: a Branch on whether it was there, then its Value
	UEdGraphNode* Priced = On(Maps, TEXT("Map_Find"), TEXT("Scores"), TEXT("TargetMap"));
	Tally.Say(Priced, TEXT("Key"), TEXT("bo"));
	UEdGraphNode* If = Next(Tally.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {}));
	Tally.Wire(Priced, TEXT("ReturnValue"), If, TEXT("Condition"));
	Keep(TEXT("Price"), Priced, TEXT("Value"));
	UEdGraphNode* Make = Tally.Add<UK2Node_MakeMap>([](UK2Node_MakeMap*) {});
	Keep(TEXT("Copy"), Make, TEXT("Map"));
	Tally.Say(Make, TEXT("Key 0"), TEXT("7"));
	Tally.Say(Make, TEXT("Value 0"), TEXT("70"));
	// For Each Loop (Map): Words = Words + Key, Total = Total + Value; then (Set): Sum = Sum + Value
	auto Grow = [&Tally](const TCHAR* Name, UClass* Of, const TCHAR* Plus, UEdGraphNode* By, const TCHAR* Out)
	{
		UEdGraphNode* Adds = Tally.Call(Of, Plus);
		Tally.Wire(Tally.Get(Name), Name, Adds, TEXT("A"));
		Tally.Wire(By, Out, Adds, TEXT("B"));
		UEdGraphNode* To = Tally.Set(Name);
		Tally.Wire(Adds, TEXT("ReturnValue"), To, Name);
		return To;
	};
	UEdGraphNode* Pairs = Next(Tally.Add<UK2Node_MapForEach>([](UK2Node_MapForEach*) {}));
	Tally.Wire(Tally.Get(TEXT("Scores")), TEXT("Scores"), Pairs, TEXT("MapPin"));
	UEdGraphNode* Says = Grow(TEXT("Words"), UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"), Pairs, TEXT("KeyPin"));
	Tally.Then(Pairs, Says);
	Tally.Then(Says, Grow(TEXT("Total"), UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"), Pairs, TEXT("ValuePin")));
	UEdGraphNode* Ones = Tally.Add<UK2Node_SetForEach>([](UK2Node_SetForEach*) {});
	Tally.Wire(Tally.Get(TEXT("Seen")), TEXT("Seen"), Ones, TEXT("SetPin"));
	Tally.Then(Pairs, Ones, TEXT("CompletedPin"));
	Tally.Then(Ones, Grow(TEXT("Sum"), UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"), Ones, TEXT("ValuePin")));

	AActor* Actor = World->SpawnActor<AActor>(Tally.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph with maps and sets builds"));
	for (int32 i = 0; i < 8; i++)
	{
		Match->Advance(1.0f / 60.0f);
	}
	using FScores = TMap<FString, int32>;
	using FNumbers = TMap<int32, int32>;
	const FScores Scores = Read<FScores>(Actor, TEXT("Scores"));
	const TSet<int32> Seen = Read<TSet<int32>>(Actor, TEXT("Seen")), Both = Read<TSet<int32>>(Actor, TEXT("Both"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d scores, '%s' %d, seen %d sum %d, both %d, found %d count %d"), Scores.Num(), *Read<FString>(Actor, TEXT("Words")), Read<int32>(Actor, TEXT("Total")),
		Seen.Num(), Read<int32>(Actor, TEXT("Sum")), Both.Num(), Read<int32>(Actor, TEXT("Found")), Read<int32>(Actor, TEXT("Count")));
	Check(Scores.Num() == 2 && Scores.FindRef(TEXT("ann")) == 5 && Scores.FindRef(TEXT("bo")) == 2 && Read<bool>(Actor, TEXT("Went")), TEXT("a map has what Details and Add gave it, less what Remove took"));
	Check(Seen.Num() == 2 && Seen.Contains(1) && Both.Num() == 1 && Both.Contains(3), TEXT("a set has each item once, and two meet in an Intersection"));
	Check(Read<TArray<FString>>(Actor, TEXT("Names")) == TArray<FString>({ TEXT("ann"), TEXT("bo") }) && Read<TArray<int32>>(Actor, TEXT("Items")) == TArray<int32>({ 3, 1 }), TEXT("Keys and To Array, in the order they were added"));
	Check(Read<int32>(Actor, TEXT("Found")) == 5 && !Read<bool>(Actor, TEXT("Zed")) && Read<int32>(Actor, TEXT("Count")) == 2, TEXT("Find, with whether it was there, and Length"));
	Check(Read<int32>(Actor, TEXT("Price")) == 2, TEXT("and Find with both of its outputs wired"));
	Check(Read<FNumbers>(Actor, TEXT("Copy")).FindRef(7) == 70, TEXT("Make Map"));
	Check(Read<FString>(Actor, TEXT("Words")) == TEXT("annbo") && Read<int32>(Actor, TEXT("Total")) == 7 && Read<int32>(Actor, TEXT("Sum")) == 4, TEXT("For Each Loop over a map and a set, one after the other"));
	Match->Stop();
	Actor->Destroy();

	Actor = nullptr; // Compiling makes it anew
	UEdGraphNode* At =On(Maps, TEXT("Map_GetKeyValueByIndex"), TEXT("Scores"), TEXT("TargetMap"));
	Keep(TEXT("Found"), At, TEXT("Value"));
	Actor = World->SpawnActor<AActor>(Tally.Compile());
	Check(!FPurrBuild::Build(World) && At->bHasCompilerMessage && At->ErrorMsg.Contains(TEXT("For Each Loop")), TEXT("a map node the match hasn't says what maps have"));
	Actor->Destroy();
}

// A node of Unreal's that the match has by another name: what's said on it is which
static void CheckAdvice(UWorld* World)
{
	UClass* System = UKismetSystemLibrary::StaticClass();
	const struct
	{
		UClass* Of;
		const TCHAR* Node;
		const TCHAR* Says;
	} All[] = {
		{ System, TEXT("LineTraceSingle"), TEXT("Use Match Line Trace By Channel,") },
		{ System, TEXT("SphereTraceMulti"), TEXT("Use Match Multi Sphere Trace By Channel,") },
		{ System, TEXT("BoxOverlapActors"), TEXT("Use Match Box Overlap Actors,") },
		{ System, TEXT("LineTraceSingleByProfile"), TEXT("The match has Match Line Trace By Channel") },
		{ System, TEXT("PrintText"), TEXT("Use Print String.") },
		{ System, TEXT("GetGameTimeInSeconds"), TEXT("Use Match Time,") },
		{ UGameplayStatics::StaticClass(), TEXT("GetWorldDeltaSeconds"), TEXT("Use Match Delta Time,") },
		{ APlayerController::StaticClass(), TEXT("GetMousePosition"), TEXT("Use Match Get Mouse Position,") },
		{ APlayerController::StaticClass(), TEXT("GetPlayerViewPoint"), TEXT("Use Match Get Player View Point,") }, // (AController's)
		{ UKismetMathLibrary::StaticClass(), TEXT("RandomFloat"), TEXT("Each machine would roll its own.") }, // (Unreal's Random Integer is under Max, and Match Random Integer up to it)
		{ UKismetArrayLibrary::StaticClass(), TEXT("Array_Length"), TEXT("choose Hide Exec pins") },
		{ UKismetArrayLibrary::StaticClass(), TEXT("Array_Random"), TEXT("Each machine would roll its own.") },
	};
	FFlowDrawing Sheet(TEXT("BP_Advice"), ASimulatedActor::StaticClass());
	Sheet.Variable(TEXT("Seconds"), FDrawing::Type(S::PC_Real));
	Sheet.Variable(TEXT("Place"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
	Sheet.Variable(TEXT("Kinds"), FDrawing::Type(S::PC_Byte, StaticEnum<EObjectTypeQuery>(), EPinContainerType::Array));
	Sheet.Compile();
	Sheet.From(Sheet.Event(TEXT("SimulatedTick")));
	TArray<UEdGraphNode*> Nodes;
	for (const auto& Is : All)
	{
		const bool bArray = Is.Of == UKismetArrayLibrary::StaticClass();
		UEdGraphNode* Node = Nodes.Add_GetRef(bArray ? Sheet.Array(Is.Node) : Sheet.Call(Is.Of, Is.Node));
		if (Node->FindPin(TEXT("ObjectTypes")))
		{
			Sheet.Wire(Sheet.Get(TEXT("Kinds")), TEXT("Kinds"), Node, TEXT("ObjectTypes"));
		}
		if (Is.Of == APlayerController::StaticClass())
		{
			Sheet.Wire(Sheet.Call(UGameplayStatics::StaticClass(), TEXT("GetPlayerController")), TEXT("ReturnValue"), Node, TEXT("self"));
		}
		if (bArray)
		{
			*FindFProperty<FEnumProperty>(Node->GetClass(), TEXT("NodePurityOverride"))->ContainerPtrToValuePtr<int8>(Node) = int8(ENodePurityOverride::Impure); // Show Exec pins, in its menu
			Node->ReconstructNode();
			Sheet.Wire(Sheet.Get(TEXT("Kinds")), TEXT("Kinds"), Node, TEXT("TargetArray"));
		}
		if (Node->FindPin(S::PN_Execute))
		{
			Sheet.Do(Node);
		}
		else if (Node->FindPin(TEXT("Location")))
		{
			Sheet.Wire(Node, TEXT("Location"), Sheet.Do(Sheet.Set(TEXT("Place"))), TEXT("Place"));
		}
		else
		{
			Sheet.Wire(Node, Node->FindPin(S::PN_ReturnValue) ? TEXT("ReturnValue") : TEXT("LocationX"), Sheet.Do(Sheet.Set(TEXT("Seconds"))), TEXT("Seconds"));
		}
	}
	AActor* Actor = World->SpawnActor<AActor>(Sheet.Compile());
	Check(!FPurrBuild::Build(World), TEXT("nodes the match has by another name stop the build"));
	for (int32 i = 0; i < Nodes.Num(); i++)
	{
		const bool bSaid = Nodes[i]->bHasCompilerMessage && Nodes[i]->ErrorMsg.Contains(All[i].Says);
		if (!bSaid)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s says '%s'"), All[i].Node, *Nodes[i]->ErrorMsg);
		}
		Check(bSaid, *FString::Printf(TEXT("and what's said on %s is what to do"), All[i].Node));
	}
	Actor->Destroy();
}

// The nodes that change an array, and Find
static void CheckArrays(UPurrMatch* Match, UWorld* World)
{
	FDrawing Pile(TEXT("BP_Pile"), ASimulatedActor::StaticClass());
	auto Has = [&Pile](const TCHAR* Name, const FEdGraphPinType& Type) { FBlueprintEditorUtils::AddMemberVariable(Pile.Blueprint, Name, Type, TEXT("")); };
	for (const TCHAR* Name : { TEXT("Items"), TEXT("Mixed"), TEXT("Wide") })
	{
		Has(Name, FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	}
	for (const TCHAR* Name : { TEXT("At"), TEXT("Again"), TEXT("Fresh"), TEXT("Where"), TEXT("Nowhere"), TEXT("Least"), TEXT("LeastAt"), TEXT("EmptyAt") })
	{
		Has(Name, FDrawing::Type(S::PC_Int));
	}
	Has(TEXT("Sorted"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	Has(TEXT("Nothing"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	Has(TEXT("Words"), FDrawing::Type(S::PC_String, nullptr, EPinContainerType::Array));
	Has(TEXT("bAlike"), FDrawing::Type(S::PC_Boolean));
	Has(TEXT("bOther"), FDrawing::Type(S::PC_Boolean));
	Has(TEXT("Went"), FDrawing::Type(S::PC_Boolean));
	Has(TEXT("Stayed"), FDrawing::Type(S::PC_Boolean));
	Pile.Compile();

	UEdGraphNode* Last = Pile.Event(TEXT("OnSpawned"));
	using FSays = TArray<TPair<const TCHAR*, const TCHAR*>>;
	auto On = [&](const TCHAR* Name, const TCHAR* Variable, const FSays& Says)
	{
		UEdGraphNode* Node = Pile.Array(Name);
		Pile.Wire(Pile.Get(Variable), Variable, Node, TEXT("TargetArray"));
		for (const TPair<const TCHAR*, const TCHAR*>& One : Says)
		{
			Pile.Say(Node, One.Key, One.Value);
		}
		return Node;
	};
	auto Next = [&](UEdGraphNode* Node) { Pile.Then(Last, Node); return Last = Node; };
	auto Keep = [&](const TCHAR* Variable, UEdGraphNode* From)
	{
		UEdGraphNode* Set = Pile.Set(Variable);
		Pile.Wire(From, TEXT("ReturnValue"), Set, Variable);
		Next(Set);
	};
	Next(On(TEXT("Array_Add"), TEXT("Items"), { { TEXT("NewItem"), TEXT("4") } }));
	Keep(TEXT("At"), Next(On(TEXT("Array_Add"), TEXT("Items"), { { TEXT("NewItem"), TEXT("5") } })));
	Next(On(TEXT("Array_Insert"), TEXT("Items"), { { TEXT("NewItem"), TEXT("3") }, { TEXT("Index"), TEXT("0") } }));
	Keep(TEXT("Again"), Next(On(TEXT("Array_AddUnique"), TEXT("Items"), { { TEXT("NewItem"), TEXT("4") } })));
	Keep(TEXT("Fresh"), Next(On(TEXT("Array_AddUnique"), TEXT("Items"), { { TEXT("NewItem"), TEXT("6") } })));
	Keep(TEXT("Where"), On(TEXT("Array_Find"), TEXT("Items"), { { TEXT("ItemToFind"), TEXT("5") } }));
	Keep(TEXT("Nowhere"), On(TEXT("Array_Find"), TEXT("Items"), { { TEXT("ItemToFind"), TEXT("50") } }));
	UEdGraphNode* More = On(TEXT("Array_Append"), TEXT("Mixed"), {});
	Pile.Wire(Pile.Get(TEXT("Items")), TEXT("Items"), More, TEXT("SourceArray"));
	Next(More); // 3 4 5 6
	Next(On(TEXT("Array_Shuffle"), TEXT("Mixed"), {}));
	Next(On(TEXT("Array_Add"), TEXT("Items"), { { TEXT("NewItem"), TEXT("4") } }));
	Keep(TEXT("Went"), Next(On(TEXT("Array_RemoveItem"), TEXT("Items"), { { TEXT("Item"), TEXT("4") } }))); // 3 5 6
	Keep(TEXT("Stayed"), Next(On(TEXT("Array_RemoveItem"), TEXT("Items"), { { TEXT("Item"), TEXT("40") } })));
	Next(On(TEXT("Array_Swap"), TEXT("Items"), { { TEXT("FirstIndex"), TEXT("0") }, { TEXT("SecondIndex"), TEXT("1") } })); // 5 3 6
	Next(On(TEXT("Array_Reverse"), TEXT("Items"), {})); // 6 3 5
	Next(On(TEXT("Array_Resize"), TEXT("Items"), { { TEXT("Size"), TEXT("2") } })); // 6 3
	Next(On(TEXT("Array_Set"), TEXT("Wide"), { { TEXT("Index"), TEXT("2") }, { TEXT("Item"), TEXT("9") }, { TEXT("bSizeToFit"), TEXT("true") } })); // 0 0 9

	// Sorts, the least of an array and where it is, and two of them compared
	Next(On(TEXT("Array_Append"), TEXT("Sorted"), {}));
	Pile.Wire(Pile.Get(TEXT("Mixed")), TEXT("Mixed"), Last, TEXT("SourceArray"));
	auto Calls = [&](UClass* Of, const TCHAR* Name, const TCHAR* Pin, const TCHAR* Variable)
	{
		UEdGraphNode* Node = Pile.Call(Of, Name);
		Pile.Wire(Pile.Get(Variable), Variable, Node, Pin);
		return Node;
	};
	Pile.Say(Next(Calls(UKismetArrayLibrary::StaticClass(), TEXT("SortIntArray"), TEXT("TargetArray"), TEXT("Sorted"))), TEXT("SortOrder"), TEXT("Descending")); // 6 5 4 3
	for (const TCHAR* Word : { TEXT("pear"), TEXT("Apple"), TEXT("fig") })
	{
		Next(On(TEXT("Array_Add"), TEXT("Words"), { { TEXT("NewItem"), Word } }));
	}
	Next(Calls(UKismetArrayLibrary::StaticClass(), TEXT("SortStringArray"), TEXT("TargetArray"), TEXT("Words")));
	UEdGraphNode* Least = Calls(UKismetMathLibrary::StaticClass(), TEXT("MinOfIntArray"), TEXT("IntArray"), TEXT("Sorted"));
	UEdGraphNode* None = Calls(UKismetMathLibrary::StaticClass(), TEXT("MaxOfIntArray"), TEXT("IntArray"), TEXT("Nothing"));
	Pile.Wire(Least, TEXT("MinValue"), Next(Pile.Set(TEXT("Least"))), TEXT("Least"));
	Pile.Wire(Least, TEXT("IndexOfMinValue"), Next(Pile.Set(TEXT("LeastAt"))), TEXT("LeastAt"));
	Pile.Wire(None, TEXT("IndexOfMaxValue"), Next(Pile.Set(TEXT("EmptyAt"))), TEXT("EmptyAt"));
	for (const TCHAR* With : { TEXT("Sorted"), TEXT("Mixed") })
	{
		UEdGraphNode* Alike = Pile.Array(TEXT("Array_Identical"));
		Pile.Wire(Pile.Get(TEXT("Sorted")), TEXT("Sorted"), Alike, TEXT("ArrayA"));
		Pile.Wire(Pile.Get(With), With, Alike, TEXT("ArrayB"));
		Keep(FCString::Strcmp(With, TEXT("Sorted")) ? TEXT("bOther") : TEXT("bAlike"), Alike);
		Next(On(TEXT("Array_Add"), TEXT("Mixed"), { { TEXT("NewItem"), TEXT("7") } }));
	}

	AActor* Actor = World->SpawnActor<AActor>(Pile.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph that changes arrays builds"));
	for (int32 i = 0; i < 8; i++)
	{
		Match->Advance(1.0f / 60.0f);
	}
	auto Number = [Actor](const TCHAR* Name) { return Read<int32>(Actor, Name); };
	const TArray<int32> Items = Read<TArray<int32>>(Actor, TEXT("Items"));
	TArray<int32> Mixed = Read<TArray<int32>>(Actor, TEXT("Mixed"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d items, %d mixed, at %d again %d fresh %d where %d nowhere %d"), Items.Num(), Mixed.Num(), Number(TEXT("At")), Number(TEXT("Again")), Number(TEXT("Fresh")), Number(TEXT("Where")), Number(TEXT("Nowhere")));
	Check(Number(TEXT("At")) == 1 && Number(TEXT("Again")) == INDEX_NONE && Number(TEXT("Fresh")) == 3, TEXT("Add says where it went, and Add Unique -1 for what was there"));
	Check(Number(TEXT("Where")) == 2 && Number(TEXT("Nowhere")) == INDEX_NONE, TEXT("Find Item"));
	Check(Read<bool>(Actor, TEXT("Went")) && !Read<bool>(Actor, TEXT("Stayed")), TEXT("Remove Item says whether it was there"));
	Check(Items == TArray<int32>({ 6, 3 }), TEXT("Insert, Remove Item, Swap, Reverse and Resize, one after the other"));
	Mixed.Sort();
	Check(Mixed == TArray<int32>({ 3, 4, 5, 6, 7, 7 }), TEXT("Append and Shuffle keep what was there"));
	Check(Read<TArray<int32>>(Actor, TEXT("Wide")) == TArray<int32>({ 0, 0, 9 }), TEXT("Set Array Elem grows an array where Size to Fit is ticked"));
	Check(Read<TArray<int32>>(Actor, TEXT("Sorted")) == TArray<int32>({ 6, 5, 4, 3 }) && Read<TArray<FString>>(Actor, TEXT("Words")) == TArray<FString>({ TEXT("Apple"), TEXT("fig"), TEXT("pear") }), TEXT("Sort Int Array, descending, and Sort String Array"));
	Check(Number(TEXT("Least")) == 3 && Number(TEXT("LeastAt")) == 3 && Number(TEXT("EmptyAt")) == INDEX_NONE, TEXT("Min of Int Array gives the least and where it is, and -1 for an empty one"));
	Check(Read<bool>(Actor, TEXT("bAlike")) && !Read<bool>(Actor, TEXT("bOther")), TEXT("Identical"));
	Match->Stop();
	Actor->Destroy();
}

// A loop's Break: the turn it's in is finished, and no other begins
static void CheckBreaks(UPurrMatch* Match, UWorld* World)
{
	FDrawing Search(TEXT("BP_Search"), ASimulatedActor::StaticClass());
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	FEdGraphPinType Map = FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Map);
	Map.PinValueType.TerminalCategory = S::PC_Int;
	FBlueprintEditorUtils::AddMemberVariable(Search.Blueprint, TEXT("Items"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array), TEXT("(1,2,3,4)"));
	FBlueprintEditorUtils::AddMemberVariable(Search.Blueprint, TEXT("Scores"), Map, TEXT("((1, 10),(2, 20),(3, 30))"));
	FBlueprintEditorUtils::AddMemberVariable(Search.Blueprint, TEXT("Seen"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Set), TEXT("(1,2,3)"));
	for (const TCHAR* Name : { TEXT("Counted"), TEXT("Turns"), TEXT("Summed"), TEXT("Worth"), TEXT("Met"), TEXT("Done") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Search.Blueprint, Name, Int);
	}
	Search.Compile();
	auto Grow = [&Search](const TCHAR* Name, UEdGraphNode* By, const TCHAR* Out)
	{
		UEdGraphNode* Adds = Search.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Search.Wire(Search.Get(Name), Name, Adds, TEXT("A"));
		By ? Search.Wire(By, Out, Adds, TEXT("B")) : Search.Say(Adds, TEXT("B"), TEXT("1"));
		UEdGraphNode* To = Search.Set(Name);
		Search.Wire(Adds, TEXT("ReturnValue"), To, Name);
		return To;
	};
	// The body: Name += Out, then Break where Out is 2
	auto Until = [&](const TCHAR* Name, UEdGraphNode* Loop, const TCHAR* Body, const TCHAR* Out, const TCHAR* Key, const TCHAR* Break)
	{
		UEdGraphNode* Sum = Grow(Name, Loop, Out);
		UEdGraphNode* Same = Search.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
		UEdGraphNode* If = Search.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		Search.Wire(Loop, Key, Same, TEXT("A"));
		Search.Say(Same, TEXT("B"), TEXT("2"));
		Search.Wire(Same, TEXT("ReturnValue"), If, TEXT("Condition"));
		Search.Then(Loop, Sum, Body);
		Search.Then(Sum, If);
		Search.Then(If, Loop, TEXT("then"), Break);
	};
	UEdGraphNode* Count = Search.Macro(TEXT("ForLoopWithBreak"));
	Search.Then(Search.Event(TEXT("OnSpawned")), Count);
	Search.Say(Count, TEXT("FirstIndex"), TEXT("1"));
	Search.Say(Count, TEXT("LastIndex"), TEXT("9"));
	// Its body is a Sequence: Break, and then what is still of that turn
	UEdGraphNode* Both = Search.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
	Search.Then(Count, Both, TEXT("LoopBody"));
	UEdGraphNode* Sum = Grow(TEXT("Counted"), Count, TEXT("Index"));
	UEdGraphNode* Same = Search.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
	UEdGraphNode* If = Search.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	Search.Wire(Count, TEXT("Index"), Same, TEXT("A"));
	Search.Say(Same, TEXT("B"), TEXT("3"));
	Search.Wire(Same, TEXT("ReturnValue"), If, TEXT("Condition"));
	Search.Then(Both, Sum, TEXT("then_0"));
	Search.Then(Sum, If);
	Search.Then(If, Count, TEXT("then"), TEXT("Break"));
	Search.Then(Both, Grow(TEXT("Turns"), nullptr, nullptr), TEXT("then_1"));

	UEdGraphNode* Each = Search.Macro(TEXT("ForEachLoopWithBreak"));
	Search.Wire(Search.Get(TEXT("Items")), TEXT("Items"), Each, TEXT("Array"));
	Search.Then(Count, Each, TEXT("Completed"), TEXT("Exec"));
	Until(TEXT("Summed"), Each, TEXT("LoopBody"), TEXT("Array Element"), TEXT("Array Element"), TEXT("Break"));
	UEdGraphNode* Pairs = Search.Add<UK2Node_MapForEach>([](UK2Node_MapForEach*) {});
	Search.Wire(Search.Get(TEXT("Scores")), TEXT("Scores"), Pairs, TEXT("MapPin"));
	Search.Then(Each, Pairs, TEXT("Completed"));
	Until(TEXT("Worth"), Pairs, TEXT("then"), TEXT("ValuePin"), TEXT("KeyPin"), TEXT("BreakPin"));
	UEdGraphNode* Ones = Search.Add<UK2Node_SetForEach>([](UK2Node_SetForEach*) {});
	Search.Wire(Search.Get(TEXT("Seen")), TEXT("Seen"), Ones, TEXT("SetPin"));
	Search.Then(Pairs, Ones, TEXT("CompletedPin"));
	Until(TEXT("Met"), Ones, TEXT("then"), TEXT("ValuePin"), TEXT("ValuePin"), TEXT("BreakPin"));
	Search.Then(Ones, Grow(TEXT("Done"), nullptr, nullptr), TEXT("CompletedPin"));

	AActor* Actor = World->SpawnActor<AActor>(Search.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph that breaks its loops builds"));
	for (int32 i = 0; i < 8; i++)
	{
		Match->Advance(1.0f / 60.0f);
	}
	auto Number = [Actor](const TCHAR* Name) { return Read<int32>(Actor, Name); };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      counted %d in %d turns, summed %d, worth %d, met %d, done %d"), Number(TEXT("Counted")), Number(TEXT("Turns")), Number(TEXT("Summed")), Number(TEXT("Worth")), Number(TEXT("Met")), Number(TEXT("Done")));
	Check(Number(TEXT("Counted")) == 6 && Number(TEXT("Turns")) == 3, TEXT("For Loop with Break ends after the turn that broke it, which is finished"));
	Check(Number(TEXT("Summed")) == 3, TEXT("For Each Loop with Break"));
	Check(Number(TEXT("Worth")) == 30 && Number(TEXT("Met")) == 3, TEXT("Break of a map's and a set's For Each Loop"));
	Check(Number(TEXT("Done")) == 1, TEXT("a broken loop goes on to Completed"));
	Match->Stop();
	Actor->Destroy();

	// After a Delay the loop is long over
	Actor = nullptr; // Compiling makes it anew
	UEdGraphNode* Wait = Search.Call(UKismetSystemLibrary::StaticClass(), TEXT("Delay"));
	Search.Pin(If, TEXT("then"), EGPD_Output)->BreakAllPinLinks();
	Search.Then(If, Wait);
	Search.Then(Wait, Count, TEXT("then"), TEXT("Break"));
	Actor = World->SpawnActor<AActor>(Search.Compile());
	Check(!FPurrBuild::Build(World) && Count->bHasCompilerMessage && Count->ErrorMsg.Contains(TEXT("after a Delay")), TEXT("a Break that comes after a Delay is refused, with why"));
	Actor->Destroy();
}

// The project's own .purr files (shared/Combat.purr), which its C++, a graph and a level's Actors have the types and the
// functions of, by the headers purr wrote of them
static void CheckShared(UPurrMatch* Match, UWorld* World)
{
	FDrawing Duelist(TEXT("BP_Duelist"), ASimulatedActor::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Duelist.Blueprint, TEXT("Mine"), FDrawing::Type(S::PC_Struct, FCombatStats::StaticStruct()));
	for (const TCHAR* Name : { TEXT("Part"), TEXT("Over") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Duelist.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	Duelist.Compile();
	// Mine = CreateStats(51), Hurt(Mine, 8), and Third(Worth(Mine)) into Part and Over
	UEdGraphNode* Make = Duelist.Call(UCombatFunctions::StaticClass(), TEXT("CreateStats"));
	Duelist.Say(Make, TEXT("health"), TEXT("51"));
	UEdGraphNode* Mine = Duelist.Set(TEXT("Mine"));
	Duelist.Wire(Make, TEXT("ReturnValue"), Mine, TEXT("Mine"));
	UEdGraphNode* Hurt = Duelist.Call(UCombatFunctions::StaticClass(), TEXT("Hurt"));
	Duelist.Wire(Duelist.Get(TEXT("Mine")), TEXT("Mine"), Hurt, TEXT("stats"));
	Duelist.Say(Hurt, TEXT("by"), TEXT("8"));
	UEdGraphNode* Worth = Duelist.Call(UScoringFunctions::StaticClass(), TEXT("Worth"));
	Duelist.Wire(Duelist.Get(TEXT("Mine")), TEXT("Mine"), Worth, TEXT("stats"));
	UEdGraphNode* Third = Duelist.Call(UCombatFunctions::StaticClass(), TEXT("Third"));
	Duelist.Wire(Worth, TEXT("ReturnValue"), Third, TEXT("all"));
	UEdGraphNode* Sets[2] = { Duelist.Set(TEXT("Part")), Duelist.Set(TEXT("Over")) };
	Duelist.Wire(Third, TEXT("ReturnValue"), Sets[0], TEXT("Part"));
	Duelist.Wire(Third, TEXT("rest"), Sets[1], TEXT("Over"));
	Duelist.Then(Duelist.Event(TEXT("SimulatedTick")), Mine);
	Duelist.Then(Mine, Hurt);
	Duelist.Then(Hurt, Third);
	Duelist.Then(Third, Sets[0]);
	Duelist.Then(Sets[0], Sets[1]);
	AActor* Drawn = World->SpawnActor<AActor>(Duelist.Compile());

	AFighter* Fighter = World->SpawnActor<AFighter>();
	FCombatStats Other;
	Check(Other.health == 100 && Other.speed == 2.5f && Other.home == FVector(1, 2, 3) && Other.stance == ECombatStance::Strike, TEXT("a shared struct starts in C++ as in Purr"));
	Other.health = 77;
	Other.hits = { 3, 4 };
	Other.stance = ECombatStance::Guard;
	Fighter->Others = { Other };
	Fighter->Stance = ECombatStance::Strike;
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a match with the project's own .purr files builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 4; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	const int32 Ticks = Fighter->Stats.hits.Num();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d ticks: %d and %d left, stance %d"), Ticks, Fighter->Stats.health, Fighter->Others.Num() ? Fighter->Others[0].health : 0, int32(Fighter->Stance));
	Check(Ticks > 0 && Fighter->Stats.health == 100 - 5 * Ticks && Fighter->Others.Num() == 2 && Fighter->Others[1].health == 40, TEXT("C++ calls their functions, and has what they give"));
	Check(Fighter->Favored == 2 * Fighter->Stats.health + 2 && Fighter->Odds.at == FIntPoint(1, 2) && Fighter->Odds.on.health == Fighter->Stats.health, TEXT("...and those of a namespace in a namespace, Combat::Rules"));
	Check(Fighter->Others.Num() && Fighter->Others[0].health == 77 - 7 * Ticks && Fighter->Others[0].hits.Num() == 2 + Ticks && Fighter->Others[0].stance == ECombatStance::Guard
		&& Fighter->Stance == ECombatStance::Strike, TEXT("a level's Actor starts with what it's given of their types"));
	const FCombatStats Has = Read<FCombatStats>(Drawn, TEXT("Mine"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the graph has %d, %d and %d over"), Has.health, Read<int32>(Drawn, TEXT("Part")), Read<int32>(Drawn, TEXT("Over")));
	Check(Has.health == 43 && Has.speed == 3 && Has.hits == TArray<int32>{ 8 } && Read<int32>(Drawn, TEXT("Part")) == 28 && Read<int32>(Drawn, TEXT("Over")) == 2,
		TEXT("and a graph calls them by their nodes, one that changes what it's wired to among them"));
	Match->Stop();
	Fighter->Destroy();
	Drawn->Destroy();
}

// Components of the project's own .purr files (shared-parts/Duel.purr and Rules/Spin.purr), given to Actors in C++, in a
// Blueprint and in the level, one of them the base of a C++ class and one of a Blueprint's. Purr's own systems run on them
static void CheckSharedParts(UPurrMatch* Match, UWorld* World)
{
	const UDuelPlayer* As = GetDefault<UDuelPlayer>();
	Check(As->health == 100 && As->stats.armor == 3 && As->glow == 0.5f && As->tint == FLinearColor(1, 0.5f, 0) && !As->target && GetDefault<USpin>()->speed == 1, TEXT("a .purr file's component starts in Unreal as in Purr"));
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	// Simulated Tick: Seen = its own health
	FDrawing Champion(TEXT("BP_Champion"), UDuelPlayer::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Champion.Blueprint, TEXT("Seen"), Int);
	Champion.Compile();
	UEdGraphNode* Seen = Champion.Set(TEXT("Seen"));
	Champion.Wire(Champion.Get(TEXT("health")), TEXT("health"), Seen, TEXT("Seen"));
	Champion.Then(Champion.Event(TEXT("SimulatedTick")), Seen);
	UClass* ChampionClass = Champion.Compile();

	// Simulated Tick: Left = Hurt(Player, 3), which its armor stops, and Sum = Worth(Player, 3)
	FDrawing Medic(TEXT("BP_Medic"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* Made = Medic.Blueprint->SimpleConstructionScript;
	USCS_Node* Player = Made->CreateNode(UDuelPlayer::StaticClass(), TEXT("Player"));
	CastChecked<UDuelPlayer>(Player->ComponentTemplate)->health = 40;
	Made->AddNode(Player);
	Made->AddNode(Made->CreateNode(USpin::StaticClass(), TEXT("Spin")));
	FBlueprintEditorUtils::AddMemberVariable(Medic.Blueprint, TEXT("Left"), Int);
	FBlueprintEditorUtils::AddMemberVariable(Medic.Blueprint, TEXT("Sum"), Int);
	Medic.Compile();
	UEdGraphNode* Hurt = Medic.Call(UDuelFunctions::StaticClass(), TEXT("Hurt"));
	Medic.Wire(Medic.Get(TEXT("Player")), TEXT("Player"), Hurt, TEXT("player"));
	Medic.Say(Hurt, TEXT("by"), TEXT("3"));
	UEdGraphNode* Left = Medic.Set(TEXT("Left"));
	Medic.Wire(Hurt, TEXT("ReturnValue"), Left, TEXT("Left"));
	UEdGraphNode* Worth = Medic.Call(UDuelFunctions::StaticClass(), TEXT("Worth"));
	Medic.Wire(Medic.Get(TEXT("Player")), TEXT("Player"), Worth, TEXT("player"));
	Medic.Say(Worth, TEXT("more"), TEXT("3"));
	UEdGraphNode* Sum = Medic.Set(TEXT("Sum"));
	Medic.Wire(Worth, TEXT("ReturnValue"), Sum, TEXT("Sum"));
	Medic.Then(Medic.Event(TEXT("SimulatedTick")), Hurt);
	Medic.Then(Hurt, Left);
	Medic.Then(Left, Sum);
	UClass* MedicClass = Medic.Compile();

	ADuelist* Ann = World->SpawnActor<ADuelist>();
	ADuelist* Bob = World->SpawnActor<ADuelist>();
	Ann->Rival = Bob;
	Ann->Spin->speed = 9;
	Bob->Player->health = 300;
	Bob->Player->hits = { 4, 5 };
	ATankCrew* Crew = World->SpawnActor<ATankCrew>();
	Crew->Tank->Shells = 2;
	AActor* Nurse = World->SpawnActor<AActor>(MedicClass);
	// One more, as Add in the level's Details gives it a component
	FDrawing Stand(TEXT("BP_Stand"), ASimulatedActor::StaticClass());
	AActor* Plain = World->SpawnActor<AActor>(Stand.Compile());
	UDuelPlayer* Own = NewObject<UDuelPlayer>(Plain, ChampionClass, TEXT("Champion"));
	Own->health = 500;
	Own->stats.armor = 11;
	Own->target = Bob;
	Own->tint = FLinearColor(0.5f, 0.25f, 2, 0.75f);
	Own->worn = { FLinearColor::Green };
	Plain->AddInstanceComponent(Own);
	Own->RegisterComponent();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose Actors have components of its .purr files builds"));
	Own->health = Own->stats.armor = Bob->Player->health = 0;
	Own->tint = FLinearColor::Transparent;
	Own->worn.Reset();
	Own->target = nullptr;
	Bob->Player->hits.Reset();
	for (int32 Frame = 0; Frame < 200 && Match->GetTick() < 60; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	auto Said = [](const TCHAR* Who, const UDuelPlayer* Is)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %d left, armor %d, %d hits, glow %f, against %s"), Who, Is->health, Is->stats.armor, Is->hits.Num(), Is->glow, *GetNameSafe(Is->target));
	};
	Said(TEXT("Ann"), Ann->Player);
	Said(TEXT("Bob"), Bob->Player);
	Said(TEXT("the champion"), Own);
	const UDuelPlayer* Tended = Nurse->FindComponentByClass<UDuelPlayer>();
	Said(TEXT("the medic"), Tended);
	Said(TEXT("the tank"), Crew->Tank);
	// Bob has 300 - (94 - 4) as they trade, and each is then mended by 3
	Check(Ann->Player->health == 213 && Bob->Player->health == 97 && Ann->Player->hits == TArray<int32>({ 10, 1 }) && Bob->Player->hits == TArray<int32>({ 4, 5, 1, 94, 1 }),
		TEXT("C++ hands them to Purr's functions, on from what the level has"));
	Check(Ann->Player->target == Bob && Own->target == Bob && !Bob->Player->target && Bob->Player->stats.armor == 4, TEXT("and a pointer to an Actor and a struct in one are the match's"));
	// A float is shown between two ticks, so the two are rounded apart
	Check(Ann->Spin->speed > 60 && FMath::IsNearlyEqual(Bob->Spin->speed, Ann->Spin->speed - 8, 0.001f), TEXT("Purr's own system runs on one in no namespace"));
	Check(Ann->Pawn->worth == 4 && Bob->Pawn->worth == 8, TEXT("one that Unreal has a class called as has Purr in front, and is Purr's"));
	Check(Crew->Tank->health == 52 && Crew->Tank->stats.armor == 1 && Crew->Tank->Shells == 0, TEXT("a C++ class that derives from one has its fields and its own"));
	Check(Tended->health == 50 && Read<int32>(Nurse, TEXT("Left")) == 50 && Read<int32>(Nurse, TEXT("Sum")) == 150 && Tended->hits.Num() > 50, TEXT("a Blueprint's Add Component gives one, and its graph calls Purr's functions of it"));
	Check(Own->health == 510 && Own->stats.armor == 11 && Read<int32>(Own, TEXT("Seen")) == 510, TEXT("and so does the level's, of a Blueprint that derives from it"));
	Check(Ann->Player->tint == FLinearColor(0.5f, 0.5f, 0.5f, 0.25f) && Bob->Player->tint == FLinearColor(0.5f, 0.5f, 0.5f, 0.5f) && Ann->Player->worn == TArray<FLinearColor>({ FLinearColor(0, 2, 1) }),
		TEXT("a color of Purr's is C++'s FLinearColor, in its fields, its lists and what its functions take and give"));
	Check(Own->tint == FLinearColor(0.5f, 0.25f, 2, 0.75f) && Own->worn == TArray<FLinearColor>({ FLinearColor::Green }) && Tended->tint == As->tint, TEXT("and the level gives one its colors"));
	Check(Ann->Player->glow == 1 && Tended->glow == 1 && Own->glow == 1, TEXT("what this machine alone has of one is shown on it"));
	int32 Others = 0;
	for (TActorIterator<ADuelist> One(World); One; ++One)
	{
		Others += *One != Ann && *One != Bob && One->Player->health == 50 && One->Spin->speed > 100;
	}
	Check(Others == 1, TEXT("and one the match spawned has its own"));
	Match->Stop();
	for (AActor* One : { static_cast<AActor*>(Ann), static_cast<AActor*>(Bob), static_cast<AActor*>(Crew), Nurse, Plain })
	{
		One->Destroy();
	}
}

// What a .purr file's events say (shared-heard/Ring.purr and Loose.purr), in the match and on this machine, and its commands
// sent from C++ and from Blueprints, by a button and by the match itself
static void CheckSharedHeard(UPurrMatch* Match, UWorld* World)
{
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	FFlowDrawing Corner(TEXT("BP_Corner"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* Made = Corner.Blueprint->SimpleConstructionScript;
	Made->AddNode(Made->CreateNode(URingPlayer::StaticClass(), TEXT("Player")));
	Made->AddNode(Made->CreateNode(UCymbal::StaticClass(), TEXT("Cymbal")));
	for (const TCHAR* Name : { TEXT("Ticks"), TEXT("Pain"), TEXT("Seen"), TEXT("Rounds"), TEXT("Loud") })
	{
		Corner.Variable(Name, Int);
	}
	for (const TCHAR* Name : { TEXT("Seen"), TEXT("Rounds"), TEXT("Loud") }) // What this machine alone hears
	{
		Corner.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Corner.Blueprint, Name)].PropertyFlags |= CPF_Transient;
	}
	Corner.Compile();
	auto Asks = [&Corner](UClass* Of, const TCHAR* Command, const TCHAR* To)
	{
		UEdGraphNode* Node = Corner.Do(Corner.Call(Of, Command));
		if (To)
		{
			Corner.Wire(Corner.Get(To), To, Node, TEXT("self"));
		}
		return Node;
	};
	// Simulated Tick: Ticks + 1, and in the third a Strike of 1
	Corner.From(Corner.Event(TEXT("SimulatedTick")));
	Corner.Grow(TEXT("Ticks"));
	Corner.When(TEXT("Ticks"), 3);
	FDrawing::Say(Asks(URingPlayer::StaticClass(), TEXT("Strike"), TEXT("Player")), TEXT("damage"), TEXT("1"));
	// What it hears: Pain in the match, and Seen, Rounds and Loud on this machine
	auto Hear = [&Corner](UScriptStruct* Event, bool bLocal, const TCHAR* Field, const TCHAR* Into)
	{
		UEdGraphNode* Node = Corner.Add<UK2Node_MatchEvent>([=](UK2Node_MatchEvent* Is) { Is->Event = Event; Is->bLocal = bLocal; });
		GetDefault<S>()->SplitPin(FDrawing::Pin(Node, TEXT("Event"), EGPD_Output));
		UEdGraphNode* Sum = Corner.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Corner.Wire(Corner.Get(Into), Into, Sum, TEXT("A"));
		Corner.Wire(Node, Field, Sum, TEXT("B"));
		Corner.From(Node);
		Corner.Wire(Sum, TEXT("ReturnValue"), Corner.Do(Corner.Set(Into)), Into);
		return Node;
	};
	Hear(FRingHit::StaticStruct(), false, TEXT("Event_damage"), TEXT("Pain"));
	UEdGraphNode* Hits = Hear(FRingHit::StaticStruct(), true, TEXT("Event_damage"), TEXT("Seen"));
	Hear(FRingRoundOver::StaticStruct(), true, TEXT("Event_number"), TEXT("Rounds"));
	Hear(FBang::StaticStruct(), true, TEXT("Event_loud"), TEXT("Loud"));
	Check(Hits->GetNodeTitle(ENodeTitleType::ListView).ToString() == TEXT("On Ring Hit (Local)"), TEXT("a Blueprint has a .purr file's event by the namespace and the name it has there"));
	// Press, of Unreal's
	Corner.Custom(TEXT("Press"));
	FDrawing::Say(Asks(URingPlayer::StaticClass(), TEXT("Strike"), TEXT("Player")), TEXT("damage"), TEXT("4"));
	UEdGraphNode* Mark = Asks(URingPlayer::StaticClass(), TEXT("Mark"), TEXT("Player"));
	UEdGraphNode* More = Corner.Add<UK2Node_MakeArray>([](UK2Node_MakeArray*) {});
	Corner.Wire(More, TEXT("Array"), Mark, TEXT("more"));
	FDrawing::Say(More, TEXT("[0]"), TEXT("6"));
	FDrawing::Say(Mark, TEXT("by"), TEXT("20"));
	FDrawing::Say(Asks(UCymbal::StaticClass(), TEXT("Strike"), TEXT("Cymbal")), TEXT("InSpeed"), TEXT("2.5"));
	Asks(URingFunctions::StaticClass(), TEXT("Restart"), nullptr);
	Asks(URingPlayer::StaticClass(), TEXT("K2_Paint"), TEXT("Player"));
	UClass* CornerClass = Corner.Compile();

	ABoxer* Ann = World->SpawnActor<ABoxer>();
	ABoxer* Bob = World->SpawnActor<ABoxer>();
	Ann->bMine = true;
	AActor* Drawn = World->SpawnActor<AActor>(CornerClass);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level that hears a .purr file's events and sends its commands builds"));
	auto Frames = [Match](int32 Count) { for (int32 i = 0; i < Count; i++) Match->Advance(1.0f / 60.0f); };
	auto Said = [](const TCHAR* Who, const ABoxer* Is)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %d left, %d marks, sore %d, round %d; %d flashes of %d, %d banners of %d, %d rings, by %d"), Who, Is->Player->health, Is->Player->marks, Is->Sore, Is->Rounds, Is->Flashes, Is->Pain,
			Is->Banners, Is->Shown, Is->Rings, Is->By.Number);
	};
	auto Of = [Drawn](const TCHAR* Name) { return Read<int32>(Drawn, Name); };
	const URingPlayer* Theirs = Drawn->FindComponentByClass<URingPlayer>();
	auto Tell = [&]()
	{
		Said(TEXT("Ann"), Ann);
		Said(TEXT("Bob"), Bob);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the graph: %d left, %d marks, pain %d, seen %d, rounds %d, loud %d"), Theirs->health, Theirs->marks, Of(TEXT("Pain")), Of(TEXT("Seen")), Of(TEXT("Rounds")), Of(TEXT("Loud")));
	};
	Frames(30);
	Tell();
	Check(Ann->Player->health == 100 && Ann->Player->marks == 10 && Ann->Rounds == 1 && Ann->Sore == 222 && Ann->Cymbal->speed == 7.5f, TEXT("simulated C++ calls its commands and sends and hears its events"));
	Check(Ann->Flashes == 2 && Ann->Pain == 18 && Ann->Rings == 1 && !Bob->Flashes && !Bob->Rings && !Bob->Sore, TEXT("ON(RingHit, Local) runs on the Actor it's said to alone"));
	Check(Ann->Banners == 2 && Ann->Shown == 1 && Bob->Banners == 2 && Bob->Rounds == 1, TEXT("ON(RingRoundOver, Local, Verified) hears what's said to all"));
	Check(Theirs->health == 99 && Of(TEXT("Pain")) == 1 && Of(TEXT("Seen")) == 1 && Of(TEXT("Rounds")) == 10, TEXT("a simulated graph calls one by its node, and graphs hear them in the match and on this machine"));
	Ann->Potion();
	Bob->Potion();
	Check(Ann->Player->health == 100, TEXT("Player->Heal(20) changes nothing where it's called"));
	Frames(20);
	Check(Ann->Player->health == 121 && Bob->Player->health == 100, TEXT("the match heals who sent it, by Player->Heal(20) and SendCommand<&URingPlayer::Heal>(1), and with ownership drops who isn't its owner"));
	Ann->Report(Bob);
	Ann->Again();
	Drawn->ProcessEvent(Drawn->FindFunctionChecked(TEXT("Press")), nullptr);
	Frames(20);
	Tell();
	Check(Ann->Player->health == 111 && Ann->Player->marks == 47 && Ann->By != FPlayerID() && Ann->By == Ann->OwnerId, TEXT("each kind of value gets there, a player and an Actor among them"));
	Check(Bob->Rounds == 3 && Bob->Banners == 4, TEXT("Ring::Restart() and a graph's Restart are the whole match's"));
	Check(Theirs->health == 95 && Theirs->marks == 23 && Drawn->FindComponentByClass<UCymbal>()->speed == 2.5f && Of(TEXT("Seen")) == 5 && Of(TEXT("Loud")) == 2, TEXT("and a Blueprint's button sends them by their nodes"));
	Match->Stop();
	Ann->Again();
	AActor* Loose = World->SpawnActor<AActor>();
	NewObject<URingPlayer>(Loose, TEXT("Astray"))->Heal(1);
	for (AActor* One : { static_cast<AActor*>(Ann), static_cast<AActor*>(Bob), Drawn, Loose })
	{
		One->Destroy();
	}
}

// The checks above, each of which leaves the level as it was, or those Only names (-Only=Cameras,Rewind) while one is being written
static void CheckMath(UPurrMatch* Match, UWorld* World)
{
	FDrawing Math(TEXT("BP_Math"), ASimulatedActor::StaticClass());
	const int32 Nodes = DrawEvery(Math);
	AActor* Sums = World->SpawnActor<AActor>(Math.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("every math and text node there is a form for builds"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d nodes"), Nodes);
	for (int32 Frame = 0; Frame < 10; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	Check(Read<double>(Sums, TEXT("V_DegCos")) == 1.0 && Read<FVector>(Sums, TEXT("V_Vector_Up")).Equals(FVector::UpVector) && Read<bool>(Sums, TEXT("V_Not_PreBool")), TEXT("with the values Unreal gives"));
	Match->Stop();
	Sums->Destroy();
}

// Each class a developer picks has a picture of the plugin's, and so has a Blueprint made of one
static void CheckIcons()
{
	FDrawing Own(TEXT("BP_Pictured"), ASimulatedActor::StaticClass());
	const TPair<const UClass*, const TCHAR*> All[] = {
		{ ASimulatedActor::StaticClass(), TEXT("SimulatedActor") }, { Own.Compile(), TEXT("SimulatedActor") }, { USimulatedComponent::StaticClass(), TEXT("SimulatedComponent") },
		{ UPurrAnimatorComponent::StaticClass(), TEXT("PurrAnimatorComponent") }, { UPurrBodyComponent::StaticClass(), TEXT("PurrBodyComponent") },
		{ UPurrWheelComponent::StaticClass(), TEXT("PurrWheelComponent") }, { UPurrCarComponent::StaticClass(), TEXT("PurrCarComponent") },
		{ UPurrCharacterMovement::StaticClass(), TEXT("PurrCharacterMovement") },
		{ UPurrChunkViewerComponent::StaticClass(), TEXT("PurrChunkViewerComponent") }, { APurrPlayerSpawner::StaticClass(), TEXT("PurrPlayerSpawner") }, { UMatchAuthenticator::StaticClass(), TEXT("MatchAuthenticator") },
		{ UCheetahStatisticsComponent::StaticClass(), TEXT("CheetahStatisticsComponent") },
	};
	for (const TPair<const UClass*, const TCHAR*>& One : All)
	{
		for (const TCHAR* Kind : { TEXT("ClassIcon"), TEXT("ClassThumbnail") })
		{
			const FSlateIcon Icon = FSlateIconFinder::FindCustomIconForClass(One.Key, Kind);
			const FSlateBrush* Brush = Icon.GetOptionalIcon();
			Check(Icon.GetStyleSetName() == "PurrStyle" && Icon.GetStyleName() == *FString::Printf(TEXT("%s.%s"), Kind, One.Value) && Brush && FPaths::FileExists(Brush->GetResourceName().ToString()),
				*FString::Printf(TEXT("%s has its %s"), *One.Key->GetName(), Kind));
		}
	}
	const ISlateStyle* Style = FSlateStyleRegistry::FindSlateStyle("PurrStyle");
	for (const TCHAR* Window : { TEXT("PurrMatchWindow"), TEXT("PurrTimeTravelWindow"), TEXT("PurrProfilerWindow"), TEXT("PurrScheduleWindow"), TEXT("PurrServerBuildWindow") })
	{
		Check(Style && Style->GetOptionalBrush(*(FString(TEXT("ClassIcon.")) + Window), nullptr, nullptr), *FString::Printf(TEXT("and there is one for %s"), Window));
	}
	Check(FPaths::FileExists(IPluginManager::Get().FindPlugin(TEXT("Purr"))->GetBaseDir() / TEXT("Resources/Icon128.png")), TEXT("and the plugin in the Plugins window"));
}

// Many simulated Actors pointing at one another in a chain: ordering their Spawns stays linear
static void CheckLargeLevel(UWorld* World)
{
	constexpr int32 Count = 600;
	TArray<AHero*> Heroes;
	Heroes.Reserve(Count);
	for (int32 i = 0; i < Count; i++)
	{
		Heroes.Add(World->SpawnActor<AHero>(FVector(i * 100.0, 0, 0), FRotator::ZeroRotator));
	}
	for (int32 i = 0; i + 1 < Count; i++)
	{
		Heroes[i]->Rival = Heroes[i + 1];
	}
	AHero* Alone = World->SpawnActor<AHero>(FVector(0, 500.0, 0), FRotator::ZeroRotator);
	const TArray<FString> Fields = { TEXT("AHero\tRival\tRival") };
	const double Began = FPlatformTime::Seconds();
	const FPurrLevelText Text = FPurrBuild::LevelText(World, Fields);
	const double TookMs = (FPlatformTime::Seconds() - Began) * 1000.0;
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d chained simulated Actors lowered in %.1f ms"), Count, TookMs);
	TArray<FString> Lines;
	Text.Purr.ParseIntoArrayLines(Lines);
	TSet<FString> Seen;
	int32 Refs = 0;
	bool bOrdered = true;
	for (const FString& Line : Lines)
	{
		if (int32 Ref = Line.Find(TEXT("Rival = ")); Ref != INDEX_NONE)
		{
			const int32 Start = Ref + 8;
			int32 End = Start;
			while (End < Line.Len() && (FChar::IsAlnum(Line[End]) || Line[End] == '_')) End++;
			const FString Target = Line.Mid(Start, End - Start);
			bOrdered &= Seen.Contains(Target);
			Refs++;
		}
		if (Line.TrimStart().StartsWith(TEXT("Entity ")))
		{
			FString Rest = Line.TrimStart().Mid(7), Name;
			if (Rest.Split(TEXT(" = "), &Name, nullptr))
			{
				Seen.Add(Name);
			}
		}
	}
	Check(Text.bGood && Refs == Count - 1 && bOrdered && TookMs < 500.0,
		TEXT("a chain of 600 simulated Actors referencing one another is ordered before what points at it, and fast"));
	Alone->Destroy();
	for (AHero* One : Heroes)
	{
		One->Destroy();
	}
}

// Share: every third of them from the second is 2/3, for a run split over several machines
static void CheckAlso(UGameInstance* Game, UPurrMatch* Match, UWorld* World, const FString& Only, const FString& Share)
{
	const TPair<const TCHAR*, TFunction<void()>> All[] = {
		{ TEXT("LargeLevel"), [&] { CheckLargeLevel(World); } },
		{ TEXT("Icons"), [&] { CheckIcons(); } },
		{ TEXT("Math"), [&] { CheckMath(Match, World); } },
		{ TEXT("Maps"), [&] { CheckMaps(Match, World); } },
		{ TEXT("Advice"), [&] { CheckAdvice(World); } },
		{ TEXT("Arrays"), [&] { CheckArrays(Match, World); } },
		{ TEXT("Breaks"), [&] { CheckBreaks(Match, World); } },
		{ TEXT("Talk"), [&] { CheckTalk(Match, World); } },
		{ TEXT("Changes"), [&] { CheckChanges(Match, World); } },
		{ TEXT("Clock"), [&] { CheckClock(Match, World); } },
		{ TEXT("Input"), [&] { CheckInput(Match, World); } },
		{ TEXT("Delays"), [&] { CheckDelays(Match, World); } },
		{ TEXT("Machines"), [&] { CheckMachines(Match, World); } },
		{ TEXT("Actions"), [&] { CheckActions(Match, World); } },
		{ TEXT("Bodies"), [&] { CheckBodies(Match, World); } },
		{ TEXT("Attached"), [&] { CheckAttached(Match, World); } },
		{ TEXT("Plains"), [&] { CheckPlains(Match, World); } },
		{ TEXT("Traces"), [&] { CheckTraces(Match, World); } },
		{ TEXT("Rewind"), [&] { CheckRewind(Match, World); } },
		{ TEXT("Visibility"), [&] { CheckVisibility(Match, World); } },
		{ TEXT("Cameras"), [&] { CheckCameras(Game, Match, World); } },
		{ TEXT("Rescale"), [&] { CheckRescale(Match, World); } },
		{ TEXT("Resize"), [&] { CheckResize(Match, World); } },
		{ TEXT("Wheels"), [&] { CheckWheels(Match, World); } },
		{ TEXT("Cars"), [&] { CheckCars(Match, World); } },
		{ TEXT("OpenLevel"), [&] { CheckOpenLevel(World); } },
		{ TEXT("ServerAuth"), [&] { CheckServerAuth(Match, World); } },
		{ TEXT("Streams"), [&] { CheckStreams(Match, World); } },
		{ TEXT("Land"), [&] { CheckLand(Match, World); } },
		{ TEXT("Complex"), [&] { CheckComplex(Match, World); } },
		{ TEXT("Joints"), [&] { CheckJoints(Match, World); } },
		{ TEXT("Channels"), [&] { CheckChannels(Match, World); } },
		{ TEXT("Trees"), [&] { CheckTrees(Match, World); } },
		{ TEXT("Cells"), [&] { CheckCells(Match, World); } },
		{ TEXT("Meshes"), [&] { CheckMeshes(Match, World); } },
		{ TEXT("Chunks"), [&] { CheckChunks(Match, World); } },
		{ TEXT("Sums"), [&] { CheckSums(Match, World); } },
		{ TEXT("Strings"), [&] { CheckStrings(Match, World); } },
		{ TEXT("Choices"), [&] { CheckSaid<AChooser>(Match, World, 30, TEXT("a call that changes something runs in the match where C++ runs it"), [](AChooser* Own) { Own->Other = NewObject<ABigChooser>(); }); } },
		{ TEXT("Lists"), [&] { CheckSaid<ASorter>(Match, World, 60, TEXT("TArray's methods and lambdas do in the match what they do in Unreal"), [](ASorter* Own) { while (Own->Others.Num() < 3) Own->Others.Add(NewObject<ASorter>()); }); } },
		{ TEXT("Orders"), [&] { CheckSaid<AClerk>(Match, World, 13, TEXT("what a line changes is found once, and in C++'s order, in the match as in Unreal"), [](AClerk*) { }); } },
		{ TEXT("Constants"), [&] { CheckSaid<AShop>(Match, World, 17, TEXT("constants, and changes a line goes on with, are in the match as in Unreal"), [](AShop*) { }); } },
		{ TEXT("Functions"), [&] { CheckSaid<ATrader>(Match, World, 20, TEXT("functions and a USTRUCT's own methods do in the match what they do in Unreal"), [](ATrader* Own) { Own->Other = NewObject<ATrader>(); }); } },
		{ TEXT("Transforms"), [&] { CheckSaid<AGantry>(Match, World, 150, TEXT("FTransform, FQuat and FMatrix do in the match what they do in Unreal"), [](AGantry*) { }); } },
		{ TEXT("Library"), [&] { CheckSaid<AAbacus>(Match, World, 160, TEXT("UKismetMathLibrary does in the match what it does in Unreal"), [](AAbacus*) { }); } },
		{ TEXT("Colors"), [&] { CheckSaid<APainter>(Match, World, 143, TEXT("FLinearColor and FColor do in the match what they do in Unreal"), [](APainter*) { }); CheckColors(Match, World); } },
		{ TEXT("Nodes"), [&] { CheckNodes(Match, World); } },
		{ TEXT("Selects"), [&] { CheckSelects(Match, World); } },
		{ TEXT("Locals"), [&] { CheckLocals(Match, World); } },
		{ TEXT("Outputs"), [&] { CheckOutputs(Match, World); } },
		{ TEXT("References"), [&] { CheckReferences(Match, World); } },
		{ TEXT("TwoNames"), [&] { CheckTwoNames(Match, World); } },
		{ TEXT("ViewCalls"), [&] { CheckViewCalls(Match, World); } },
		{ TEXT("NativeEvents"), [&] { CheckNativeEvents(Match, World); } },
		{ TEXT("Parts"), [&] { CheckParts(Match, World); } },
		{ TEXT("Walks"), [&] { CheckWalks(Match, World); } },
		{ TEXT("Forces"), [&] { CheckForces(Match, World); } },
		{ TEXT("Motors"), [&] { CheckMotors(Match, World); } },
		{ TEXT("Constraints"), [&] { CheckConstraints(Match, World); } },
		{ TEXT("Colliders"), [&] { CheckColliders(Match, World); } },
		{ TEXT("Sizes"), [&] { CheckSizes(Match, World); } },
		{ TEXT("Places"), [&] { CheckPlaces(Match, World); } },
		{ TEXT("Columns"), [&] { CheckColumns(Match, World); } },
		{ TEXT("Shared"), [&] { CheckShared(Match, World); } },
		{ TEXT("SharedParts"), [&] { CheckSharedParts(Match, World); } },
		{ TEXT("SharedHeard"), [&] { CheckSharedHeard(Match, World); } },
		{ TEXT("Tags"), [&] { CheckTags(Match, World); } },
		{ TEXT("Interfaces"), [&] { CheckInterfaces(Match, World); CheckAnswers(Match, World); } },
		{ TEXT("Spawner"), [&] { CheckSpawner(Match, World); } },
		{ TEXT("Planes"), [&] { CheckPlanes(Match, World); } },
		{ TEXT("Types"), [&] { CheckTypes(Match, World); } },
		{ TEXT("MadeEvents"), [&] { if (!Only.IsEmpty()) CheckMadeEvents(Match, World); } }, // Else it was the first
		{ TEXT("MadeResult"), [&] { if (!Only.IsEmpty()) CheckMadeResult(Match, World); } }, // Else it was the second
		{ TEXT("Avoidance"), [&] { if (!Only.IsEmpty()) CheckAvoidance(Match, World); } }, // Else it was the third
		{ TEXT("Result"), [&] { CheckResult(Match, World); } },
		{ TEXT("Animators"), [&] { CheckAnimators(Match, World); } },
		{ TEXT("AnimCurves"), [&] { CheckAnimCurves(Match, World); } },
		{ TEXT("Timers"), [&] { CheckTimers(Match, World); } },
		{ TEXT("Macros"), [&] { CheckMacros(Match, World); } },
		{ TEXT("Searches"), [&] { CheckSearches(Match, World); } },
		{ TEXT("Endless"), [&] { CheckEndless(Match, World); } },
		{ TEXT("OldSave"), [&] { CheckOldSave(Match, World); } },
		{ TEXT("Assets"), [&] { CheckAssets(Match, World); } },
		{ TEXT("Tables"), [&] { CheckTables(Match, World); } },
		{ TEXT("Curves"), [&] { CheckCurves(Match, World); } },
		{ TEXT("Timelines"), [&] { CheckTimelines(Match, World); } },
		{ TEXT("Navigation"), [&] { CheckNavigation(Match, World); } },
		{ TEXT("Obstacles"), [&] { CheckObstacles(Match, World); } },
		{ TEXT("Links"), [&] { CheckLinks(Match, World); } },
		{ TEXT("EventGraphs"), [&] { CheckEventGraphs(World); } },
		{ TEXT("PlainGraphs"), [&] { CheckPlainGraphs(World); } },
		{ TEXT("LostNodes"), [&] { CheckLostNodes(World); } },
		{ TEXT("Packages"), [&] { if (!Only.IsEmpty()) CheckPackages(); } }, // Else it was checked before the level began
		{ TEXT("LeftOut"), [&] { CheckLeftOut(); } },
		{ TEXT("Telemetry"), [&] { CheckTelemetry(); } },
		{ TEXT("NextLevels"), [&] { CheckNextLevels(Match, World); } },
		{ TEXT("StartAgain"), [&] { CheckStartAgain(Match, World); } },
		{ TEXT("Shortcuts"), [&] { CheckShortcuts(Match, World); } },
		{ TEXT("Filters"), [&] { CheckFilterGraphs(Match, World); } },
		{ TEXT("Packets"), [&] { CheckPackets(Match, World); } },
		{ TEXT("Killed"), [&] { CheckKilled(World); } },
		{ TEXT("Glides"), [&] { CheckGlides(Match, World); } },
		{ TEXT("Settings"), [&] { CheckSettings(World); } },
		{ TEXT("AnimSettings"), [&] { CheckAnimSettings(World); } },
	};
	TArray<FString> Names;
	Only.ParseIntoArray(Names, TEXT(","));
	FString Mine, Of;
	const bool bShared = Share.Split(TEXT("/"), &Mine, &Of);
	int32 At = 0;
	for (const TPair<const TCHAR*, TFunction<void()>>& One : All)
	{
		const bool bMine = !bShared || At % FCString::Atoi(*Of) == FCString::Atoi(*Mine) - 1;
		At++;
		if (Only.IsEmpty() ? bMine : Names.Remove(One.Key) > 0)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST ran %s"), One.Key);
			TSet<AActor*> Before;
			for (TActorIterator<ASimulatedActor> Actor(World); Actor; ++Actor)
			{
				Before.Add(*Actor);
			}
			One.Value();
			TArray<AActor*> Left; // What its matches spawned, which the next check's level would have
			for (TActorIterator<ASimulatedActor> Actor(World); Actor; ++Actor)
			{
				if (!Before.Contains(*Actor))
				{
					Left.Add(*Actor);
				}
			}
			for (AActor* Actor : Left)
			{
				Actor->Destroy();
			}
		}
	}
	Check(Names.IsEmpty(), TEXT("each check that was asked for is one there is"));
}

void CheckBlueprints(UGameInstance* Game, UWorld* World, const FString& Only, const FString& Share)
{
	if (!Only.IsEmpty())
	{
		CheckAlso(Game, Game->GetSubsystem<UPurrMatch>(), World, Only, FString());
		return;
	}
	for (TActorIterator<ASimulatedActor> Actor(World); Actor; ++Actor)
	{
		Actor->Destroy();
	}
	if (!Share.IsEmpty() && !Share.StartsWith(TEXT("1/"))) // The first share's are those below
	{
		CheckAlso(Game, Game->GetSubsystem<UPurrMatch>(), World, Only, Share);
		return;
	}
	CheckMadeEvents(Game->GetSubsystem<UPurrMatch>(), World); // First: with none of the project's C++, no Blueprint may be there that needs it
	CheckMadeResult(Game->GetSubsystem<UPurrMatch>(), World);
	CheckAvoidance(Game->GetSubsystem<UPurrMatch>(), World);
	FDrawing Brain(TEXT("BP_Brain"), ASimulatedActor::StaticClass());
	UBlueprint* Of = Brain.Blueprint;
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	FBlueprintEditorUtils::AddMemberVariable(Of, TEXT("Ticks"), Int);
	FBlueprintEditorUtils::AddMemberVariable(Of, TEXT("Total Score"), Int, TEXT("5")); // With a space, as Unreal lets one
	FBlueprintEditorUtils::AddMemberVariable(Of, TEXT("Found"), Int);
	FBlueprintEditorUtils::AddMemberVariable(Of, TEXT("Shown"), Int);
	FBlueprintEditorUtils::AddMemberVariable(Of, TEXT("Numbers"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	FBlueprintEditorUtils::AddMemberVariable(Of, TEXT("Kid"), FDrawing::Type(S::PC_Object, AMark::StaticClass()));
	Of->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Of, TEXT("Shown"))].PropertyFlags |= CPF_Transient;
	Brain.Compile();

	// int Bump(int By) { return Ticks + By; }
	UEdGraph* Events = Brain.Graph;
	UEdGraph* Bump = FBlueprintEditorUtils::CreateNewGraph(Of, TEXT("Bump"), UEdGraph::StaticClass(), S::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UFunction>(Of, Bump, true, nullptr);
	Brain.Graph = Bump;
	TArray<UK2Node_FunctionEntry*> Entry;
	Bump->GetNodesOfClass(Entry);
	Entry[0]->CreateUserDefinedPin(TEXT("By"), Int, EGPD_Output);
	UK2Node_FunctionResult* Result = Brain.Add<UK2Node_FunctionResult>([](UK2Node_FunctionResult*) {});
	Result->CreateUserDefinedPin(TEXT("Sum"), Int, EGPD_Input);
	UEdGraphNode* Sum = Brain.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Brain.Wire(Brain.Get(TEXT("Ticks")), TEXT("Ticks"), Sum, TEXT("A"));
	Brain.Wire(Entry[0], TEXT("By"), Sum, TEXT("B"));
	Brain.Wire(Sum, TEXT("ReturnValue"), Result, TEXT("Sum"));
	Brain.Then(Entry[0], Result);
	Brain.Graph = Events;
	UClass* Class = Brain.Compile();

	// On Spawned: Numbers gets 2, 4, 6; then a mark, whose Poked is set as it's spawned
	UEdGraphNode* Spawned = Brain.Event(TEXT("OnSpawned"));
	UEdGraphNode* Loop = Brain.Macro(TEXT("ForLoop"));
	Brain.Then(Spawned, Loop);
	Brain.Say(Loop, TEXT("FirstIndex"), TEXT("1"));
	Brain.Say(Loop, TEXT("LastIndex"), TEXT("3"));
	UEdGraphNode* Twice = Brain.Call(UKismetMathLibrary::StaticClass(), TEXT("Multiply_IntInt"));
	Brain.Wire(Loop, TEXT("Index"), Twice, TEXT("A"));
	Brain.Say(Twice, TEXT("B"), TEXT("2"));
	UEdGraphNode* Put = Brain.Array(TEXT("Array_Add"));
	Brain.Wire(Brain.Get(TEXT("Numbers")), TEXT("Numbers"), Put, TEXT("TargetArray"));
	Brain.Wire(Twice, TEXT("ReturnValue"), Put, TEXT("NewItem"));
	Brain.Then(Loop, Put, TEXT("LoopBody"));
	UEdGraphNode* Spawn = Brain.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSpawn"));
	Brain.Choose(Spawn, TEXT("Class"), AMark::StaticClass());
	Brain.Say(Spawn, TEXT("Location"), TEXT("1,2,3"));
	Brain.Then(Loop, Spawn, TEXT("Completed"));
	UEdGraphNode* Keep = Brain.Set(TEXT("Kid"));
	Brain.Wire(Spawn, TEXT("ReturnValue"), Keep, TEXT("Kid"));
	Brain.Then(Spawn, Keep);
	UEdGraphNode* Poke = Brain.Set(TEXT("Poked"), AMark::StaticClass());
	Brain.Wire(Keep, TEXT("Output_Get"), Poke, TEXT("self"));
	Brain.Say(Poke, TEXT("Poked"), TEXT("33"));
	Brain.Then(Keep, Poke);

	// Simulated Tick: an even tick scores 10 and an odd one 1; either way on to Ticks = Bump(1), a step, and a count of marks
	UEdGraphNode* Tick = Brain.Event(TEXT("SimulatedTick"));
	UEdGraphNode* Branch = Brain.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	UEdGraphNode* Rest = Brain.Call(UKismetMathLibrary::StaticClass(), TEXT("Percent_IntInt"));
	Brain.Wire(Brain.Get(TEXT("Ticks")), TEXT("Ticks"), Rest, TEXT("A"));
	Brain.Say(Rest, TEXT("B"), TEXT("2"));
	UEdGraphNode* Even = Brain.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
	Brain.Wire(Rest, TEXT("ReturnValue"), Even, TEXT("A"));
	Brain.Wire(Even, TEXT("ReturnValue"), Branch, TEXT("Condition"));
	Brain.Then(Tick, Branch);
	UEdGraphNode* Count = Brain.Set(TEXT("Ticks"));
	for (const bool bEven : { true, false })
	{
		UEdGraphNode* More = Brain.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Brain.Wire(Brain.Get(TEXT("Total Score")), TEXT("Total Score"), More, TEXT("A"));
		Brain.Say(More, TEXT("B"), bEven ? TEXT("10") : TEXT("1"));
		UEdGraphNode* Score = Brain.Set(TEXT("Total Score"));
		Brain.Wire(More, TEXT("ReturnValue"), Score, TEXT("Total Score"));
		Brain.Then(Branch, Score, bEven ? TEXT("then") : TEXT("else"));
		Brain.Then(Score, Count);
	}
	UEdGraphNode* Bumped = Brain.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(TEXT("Bump")); });
	Brain.Say(Bumped, TEXT("By"), TEXT("1"));
	// It isn't pure, so it runs on the way
	UEdGraphNode* Step = Brain.Call(AActor::StaticClass(), TEXT("K2_AddActorWorldOffset"));
	Brain.Say(Step, TEXT("DeltaLocation"), TEXT("1,0,0"));
	Brain.Pin(Count, TEXT("execute"), EGPD_Input)->BreakAllPinLinks();
	for (UEdGraphNode* Node : TArray<UEdGraphNode*>(Events->Nodes))
	{
		const UK2Node_VariableSet* Sets = Cast<UK2Node_VariableSet>(Node);
		if (Sets && Sets->GetVarName() == TEXT("Total Score"))
		{
			Brain.Then(Node, Bumped);
		}
	}
	Brain.Then(Bumped, Count);
	Brain.Wire(Bumped, TEXT("Sum"), Count, TEXT("Ticks"));
	Brain.Then(Count, Step);
	UEdGraphNode* None = Brain.Set(TEXT("Found"));
	Brain.Then(Step, None);
	UEdGraphNode* Each = Brain.Macro(TEXT("ForEachLoop"));
	UEdGraphNode* Marks = Brain.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchFindAll"));
	Brain.Choose(Marks, TEXT("Class"), AMark::StaticClass());
	Brain.Wire(Marks, TEXT("ReturnValue"), Each, TEXT("Array"));
	Brain.Then(None, Each, TEXT("then"), TEXT("Exec"));
	UEdGraphNode* One = Brain.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Brain.Wire(Brain.Get(TEXT("Found")), TEXT("Found"), One, TEXT("A"));
	Brain.Say(One, TEXT("B"), TEXT("1"));
	UEdGraphNode* Another = Brain.Set(TEXT("Found"));
	Brain.Wire(One, TEXT("ReturnValue"), Another, TEXT("Found"));
	Brain.Then(Each, Another, TEXT("LoopBody"));
	Class = Brain.Compile();

	// A Blueprint of it, whose tick comes after its parent's
	FDrawing Child(TEXT("BP_Child"), Class);
	FBlueprintEditorUtils::AddMemberVariable(Child.Blueprint, TEXT("Seen"), Int);
	Child.Compile();
	UEdGraphNode* Saw = Child.Set(TEXT("Seen"));
	Child.Wire(Child.Get(TEXT("Ticks")), TEXT("Ticks"), Saw, TEXT("Seen"));
	Child.Then(Child.Event(TEXT("SimulatedTick")), Saw);
	UClass* ChildClass = Child.Compile();

	AActor* Actor = World->SpawnActor<AActor>(ChildClass, FVector(100, 0, 0), FRotator::ZeroRotator);
	UPurrMatch* Match = Game->GetSubsystem<UPurrMatch>();
	Check(FPurrBuild::Build(World), TEXT("a Blueprint's simulated graphs build into the match"));
	Check(Match->Start(FString()), TEXT("and it starts"));
	auto Frames = [Match](int32 Count)
	{
		for (int32 Frame = 0; Frame < Count; Frame++)
		{
			Match->Advance(1.0f / 60.0f);
		}
	};
	Frames(20);
	const int32 Ticks = Read<int32>(Actor, TEXT("Ticks")), Score = Read<int32>(Actor, TEXT("Total Score"));
	const AMark* Kid = Cast<AMark>(Read<TObjectPtr<AActor>>(Actor, TEXT("Kid")));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      ticks %d score %d found %d seen %d kid %s"), Ticks, Score, Read<int32>(Actor, TEXT("Found")), Read<int32>(Actor, TEXT("Seen")), *GetNameSafe(Kid));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      poked %d at %s"), Kid ? Kid->Poked : 0, Kid ? *Kid->GetActorLocation().ToString() : TEXT(""));
	Check(Read<TArray<int32>>(Actor, TEXT("Numbers")) == TArray<int32>({ 2, 4, 6 }), TEXT("On Spawned's For Loop fills an array, once"));
	Check(Kid && Kid->Poked == 33 && Kid->GetActorLocation().Equals(FVector(1, 2, 3)), TEXT("and Match Spawn gives an Actor the next nodes set up"));
	Check(Ticks > 10 && Score == 5 + (Ticks + 1) / 2 * 10 + Ticks / 2, TEXT("a Branch runs one side, then what both lead to, from what Details start with"));
	Check(FMath::IsNearlyEqual(Actor->GetActorLocation().X, 100.0 + Ticks, 1.0), TEXT("the Actor moves"));
	Check(Read<int32>(Actor, TEXT("Found")) == 1, TEXT("For Each Loop goes over Match Find All"));
	Check(Read<int32>(Actor, TEXT("Seen")) == Ticks, TEXT("a child Blueprint's tick comes after its parent's"));
	Match->Stop();

	// The other nodes: a Sequence, a Cast either way, a split and a joined vector, text, a custom event and a key
	Actor->Destroy();
	FDrawing More(TEXT("BP_More"), ABase::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(More.Blueprint, TEXT("Words"), FDrawing::Type(S::PC_String));
	FBlueprintEditorUtils::AddMemberVariable(More.Blueprint, TEXT("Where"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
	for (const TCHAR* Name : { TEXT("Is"), TEXT("Not"), TEXT("Told"), TEXT("Keys") })
	{
		FBlueprintEditorUtils::AddMemberVariable(More.Blueprint, Name, Int);
	}
	More.Compile();
	UEdGraphNode* Steps = More.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
	More.Then(More.Event(TEXT("SimulatedTickWithOwner")), Steps);
	UEdGraphNode* Casts = More.Add<UK2Node_DynamicCast>([](UK2Node_DynamicCast* Node) { Node->TargetType = AMark::StaticClass(); });
	UEdGraphNode* Self = More.Add<UK2Node_Self>([](UK2Node_Self*) {});
	More.Wire(Self, TEXT("self"), Casts, TEXT("Object"));
	More.Then(Steps, Casts, TEXT("then_0"));
	for (const TCHAR* Name : { TEXT("Is"), TEXT("Not") })
	{
		UEdGraphNode* Flag = More.Set(Name);
		More.Say(Flag, Name, TEXT("1"));
		More.Then(Casts, Flag, Name[0] == 'I' ? TEXT("then") : TEXT("CastFailed"));
	}
	UEdGraphNode* Said = More.Call(UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"));
	UEdGraphNode* Digits = More.Call(UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"));
	More.Say(Digits, TEXT("InInt"), TEXT("42"));
	More.Say(Said, TEXT("A"), TEXT("say \"\\é\" "));
	More.Wire(Digits, TEXT("ReturnValue"), Said, TEXT("B"));
	UEdGraphNode* Words = More.Set(TEXT("Words"));
	More.Wire(Said, TEXT("ReturnValue"), Words, TEXT("Words"));
	More.Then(Steps, Words, TEXT("then_1"));
	UEdGraphNode* Print = More.Call(UKismetSystemLibrary::StaticClass(), TEXT("PrintString"));
	More.Wire(Said, TEXT("ReturnValue"), Print, TEXT("InString"));
	More.Then(Words, Print);
	UEdGraphNode* At = More.Call(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
	GetDefault<S>()->SplitPin(More.Pin(At, TEXT("ReturnValue"), EGPD_Output));
	UEdGraphNode* Where = More.Set(TEXT("Where"));
	GetDefault<S>()->SplitPin(More.Pin(Where, TEXT("Where"), EGPD_Input));
	More.Wire(At, TEXT("ReturnValue_X"), Where, TEXT("Where_Z"));
	More.Say(Where, TEXT("Where_X"), TEXT("2.5"));
	More.Then(Print, Where);
	UK2Node_CustomEvent* Tells = More.Add<UK2Node_CustomEvent>([](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = TEXT("Tell It"); });
	Tells->CreateUserDefinedPin(TEXT("How Many"), Int, EGPD_Output);
	UEdGraphNode* Told = More.Set(TEXT("Told"));
	More.Wire(Tells, TEXT("How Many"), Told, TEXT("Told"));
	More.Then(Tells, Told);
	More.Compile();
	UEdGraphNode* Tell = More.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(TEXT("Tell It")); });
	More.Say(Tell, TEXT("How Many"), TEXT("7"));
	More.Then(Where, Tell);
	UEdGraphNode* Down = More.Call(UPurrInputNodes::StaticClass(), TEXT("MatchIsKeyDown"));
	More.Say(Down, TEXT("Key"), TEXT("W"));
	UEdGraphNode* If = More.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	More.Wire(Down, TEXT("ReturnValue"), If, TEXT("Condition"));
	More.Then(Tell, If);
	UEdGraphNode* Keys = More.Set(TEXT("Keys"));
	More.Say(Keys, TEXT("Keys"), TEXT("1"));
	More.Then(If, Keys);
	UEdGraphNode* Joined = More.Event(TEXT("OnPlayerJoined"));
	UEdGraphNode* Give = More.Call(ASimulatedActor::StaticClass(), TEXT("GiveOwnership"));
	More.Wire(Joined, TEXT("Player"), Give, TEXT("Player"));
	More.Then(Joined, Give);
	// Is Valid, then For Each Loop over an array, While Loop, Select and Switch on Enum, each one's end going on to the next
	FBlueprintEditorUtils::AddMemberVariable(More.Blueprint, TEXT("List"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array), TEXT("(3,4,5)"));
	FBlueprintEditorUtils::AddMemberVariable(More.Blueprint, TEXT("Step"), FDrawing::Type(S::PC_Byte, StaticEnum<EStep>()), TEXT("Second"));
	for (const TCHAR* Name : { TEXT("Valid"), TEXT("Total"), TEXT("Turns"), TEXT("Picked"), TEXT("Case") })
	{
		FBlueprintEditorUtils::AddMemberVariable(More.Blueprint, Name, Int);
	}
	More.Compile();
	auto Grow = [&More](const TCHAR* Name, UEdGraphNode* By, const TCHAR* Out) // Name = Name + By
	{
		UEdGraphNode* Plus = More.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		More.Wire(More.Get(Name), Name, Plus, TEXT("A"));
		By ? More.Wire(By, Out, Plus, TEXT("B")) : More.Say(Plus, TEXT("B"), TEXT("1"));
		UEdGraphNode* To = More.Set(Name);
		More.Wire(Plus, TEXT("ReturnValue"), To, Name);
		return To;
	};
	UEdGraphNode* Valid = More.Macro(TEXT("IsValid"));
	More.Wire(Self, TEXT("self"), Valid, TEXT("InputObject"));
	More.Then(More.Event(TEXT("SimulatedTick")), Valid, TEXT("then"), TEXT("exec"));
	UEdGraphNode* Yes = More.Set(TEXT("Valid"));
	More.Say(Yes, TEXT("Valid"), TEXT("1"));
	More.Then(Valid, Yes, TEXT("Is Valid"));
	UEdGraphNode* Zero = More.Set(TEXT("Total"));
	UEdGraphNode* Skip = More.Call(ABase::StaticClass(), TEXT("Skip"));
	More.Say(Skip, TEXT("By"), TEXT("100"));
	More.Then(Yes, Skip);
	More.Then(Skip, Zero);
	UEdGraphNode* Over = More.Macro(TEXT("ForEachLoop"));
	More.Wire(More.Get(TEXT("List")), TEXT("List"), Over, TEXT("Array"));
	More.Then(Zero, Over, TEXT("then"), TEXT("Exec"));
	UEdGraphNode* Element = Grow(TEXT("Total"), Over, TEXT("Array Element"));
	More.Then(Over, Element, TEXT("LoopBody"));
	More.Then(Element, Grow(TEXT("Total"), Over, TEXT("Array Index")));
	UEdGraphNode* While = More.Macro(TEXT("WhileLoop"));
	UEdGraphNode* Less = More.Call(UKismetMathLibrary::StaticClass(), TEXT("Less_IntInt"));
	More.Wire(More.Get(TEXT("Turns")), TEXT("Turns"), Less, TEXT("A"));
	More.Say(Less, TEXT("B"), TEXT("4"));
	More.Wire(Less, TEXT("ReturnValue"), While, TEXT("Condition"));
	More.Then(Over, While, TEXT("Completed"));
	More.Then(While, Grow(TEXT("Turns"), nullptr, nullptr), TEXT("LoopBody"));
	UEdGraphNode* Select = More.Add<UK2Node_Select>([](UK2Node_Select*) {});
	UEdGraphNode* Pick = More.Set(TEXT("Picked"));
	More.Wire(Select, TEXT("ReturnValue"), Pick, TEXT("Picked"));
	More.Wire(Less, TEXT("ReturnValue"), Select, TEXT("Index"));
	More.Say(Select, TEXT("Option 0"), TEXT("10"));
	More.Say(Select, TEXT("Option 1"), TEXT("20"));
	More.Then(While, Pick, TEXT("Completed"));
	UEdGraphNode* Switch = More.Add<UK2Node_SwitchEnum>([](UK2Node_SwitchEnum* Node) { Node->SetEnum(StaticEnum<EStep>()); });
	More.Wire(More.Get(TEXT("Step")), TEXT("Step"), Switch, TEXT("Selection"));
	More.Then(Pick, Switch);
	for (const TCHAR* Name : { TEXT("First"), TEXT("Second") })
	{
		UEdGraphNode* Case = More.Set(TEXT("Case"));
		More.Say(Case, TEXT("Case"), Name[0] == 'F' ? TEXT("1") : TEXT("2"));
		More.Then(Switch, Case, Name);
	}
	AActor* Other = World->SpawnActor<AActor>(More.Compile(), FVector(8, 0, 0), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph with a Cast, a Sequence, loops and events of its own builds"));
	Frames(10);
	Check(Read<int32>(Other, TEXT("Is")) == 0 && Read<int32>(Other, TEXT("Not")) == 1, TEXT("a Cast goes the way it should"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      words '%s'"), *Read<FString>(Other, TEXT("Words")));
	Check(Read<FString>(Other, TEXT("Words")) == TEXT("say \"\\é\" 42"), TEXT("a Sequence goes on, and text is as it was typed"));
	Check(Read<FVector>(Other, TEXT("Where")).Equals(FVector(2.5, 0, 8)), TEXT("split pins are the parts of a vector"));
	Check(Read<int32>(Other, TEXT("Told")) == 7, TEXT("a custom event is called with what it's given"));
	Check(Read<int32>(Other, TEXT("Keys")) == 1, TEXT("and a key is the player's, still held"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      valid %d total %d turns %d picked %d case %d"), Read<int32>(Other, TEXT("Valid")), Read<int32>(Other, TEXT("Total")),
		Read<int32>(Other, TEXT("Turns")), Read<int32>(Other, TEXT("Picked")), Read<int32>(Other, TEXT("Case")));
	Check(Read<int32>(Other, TEXT("Valid")) == 1 && Read<int32>(Other, TEXT("Total")) == 3 + 4 + 5 + 0 + 1 + 2, TEXT("Is Valid, and For Each Loop with each element and its index"));
	Check(Read<int32>(Other, TEXT("Beats")) > 500, TEXT("a C++ class's own function is called from its Blueprint"));
	Check(Read<int32>(Other, TEXT("Turns")) == 4 && Read<int32>(Other, TEXT("Picked")) == 10 && Read<int32>(Other, TEXT("Case")) == 2, TEXT("While Loop, Select and Switch on Enum"));
	Match->Stop();
	Other->Destroy();

	// With no Blueprint of the above in the level: the project's C++ alone is nearly all the components a match may have
	CheckAlso(Game, Match, World, FString(), Share);
	Actor = World->SpawnActor<AActor>(ChildClass);

	// What the match can't do is said on its node, and taken back once it's mended
	UEdGraphNode* Wait = Brain.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
	Brain.Then(Another, Wait);
	Brain.Compile();
	Check(!FPurrBuild::Build(World), TEXT("a node the match can't run stops the build"));
	Check(Wait->bHasCompilerMessage && Wait->ErrorType == EMessageSeverity::Error && Wait->ErrorMsg.Contains(TEXT("Type the function's name in Function Name")), TEXT("and says so on the node"));
	Wait->BreakAllNodeLinks();
	Brain.Compile();
	UEdGraphNode* Early = Brain.Call(AMark::StaticClass(), TEXT("Spend")); // Its own function, before its On Early Spawned
	Brain.Wire(Keep, TEXT("Output_Get"), Early, TEXT("self"));
	Brain.Say(Early, TEXT("Cost"), TEXT("1"));
	Brain.Then(Poke, Early);
	Brain.Compile();
	Check(FPurrBuild::Build(World) && !Early->bHasCompilerMessage && Match->Start(FString()), TEXT("an Actor's own function may be called as soon as it's spawned"));
	Frames(20);
	Actor = UGameplayStatics::GetActorOfClass(World, ChildClass); // Compiling made it anew
	Kid = Actor ? Cast<AMark>(Read<TObjectPtr<AActor>>(Actor, TEXT("Kid"))) : nullptr;
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      poked %d once it's spent"), Kid ? Kid->Poked : 0);
	Check(Kid && Kid->Poked == 32, TEXT("...and it runs on what the node before it set"));
	Match->Stop();
	UEdGraphNode* Attach = Brain.Call(AActor::StaticClass(), TEXT("K2_AttachToActor"));
	Brain.Wire(Keep, TEXT("Output_Get"), Attach, TEXT("self"));
	Brain.Wire(Brain.Add<UK2Node_Self>([](UK2Node_Self*) {}), TEXT("self"), Attach, TEXT("ParentActor"));
	for (const TCHAR* Rule : { TEXT("LocationRule"), TEXT("RotationRule"), TEXT("ScaleRule") }) Brain.Say(Attach, Rule, TEXT("KeepRelative"));
	Brain.Then(Early, Attach);
	UEdGraphNode* Moves = Brain.Call(AActor::StaticClass(), TEXT("K2_AddActorWorldOffset")); // Which would go by what it was on before
	Brain.Wire(Keep, TEXT("Output_Get"), Moves, TEXT("self"));
	Brain.Then(Attach, Moves);
	Brain.Compile();
	Check(!FPurrBuild::Build(World) && Moves->bHasCompilerMessage && Moves->ErrorMsg.Contains(TEXT("what it's attached to changes as the tick ends")), TEXT("what purr refuses is said on its node too"));
	Attach->BreakAllNodeLinks();
	Brain.Then(Early, Moves);
	Brain.Compile();
	Check(FPurrBuild::Build(World) && !Moves->bHasCompilerMessage && !Attach->bHasCompilerMessage && !Wait->bHasCompilerMessage, TEXT("which is taken back when it's mended"));
}

// A graph compiled while its match plays: `Automation RunTests Purr.Graph`

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrGraphTest, "Purr.Graph", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrGraphTest::RunTest(const FString&)
{
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D);
	const TSharedRef<FDrawing> Sign = MakeShared<FDrawing>(TEXT("BP_Sign"), ASimulatedActor::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Sign->Blueprint, TEXT("Shows"), FDrawing::Type(S::PC_Int));
	FBlueprintEditorUtils::AddMemberVariable(Sign->Blueprint, TEXT("Beats"), FDrawing::Type(S::PC_Int));
	FBlueprintEditorUtils::AddMemberVariable(Sign->Blueprint, TEXT("Preview"), FDrawing::Type(S::PC_Int));
	FBlueprintEditorUtils::AddMemberVariable(Sign->Blueprint, TEXT("Words"), FDrawing::Type(S::PC_String));
	Sign->Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Sign->Blueprint, TEXT("Preview"))].PropertyFlags |= CPF_Transient;
	Sign->Compile();
	UK2Node_CustomEvent* Preview = Sign->Add<UK2Node_CustomEvent>([](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = TEXT("SetSignPreview"); });
	Preview->CreateUserDefinedPin(TEXT("Value"), FDrawing::Type(S::PC_Int), EGPD_Output);
	UK2Node_MatchCommand* Local = Sign->Add<UK2Node_MatchCommand>([](UK2Node_MatchCommand* Node) { Node->bDev = true; Node->bLocal = true; });
	UEdGraphNode* SetPreview = Sign->Set(TEXT("Preview"));
	Sign->Then(Preview, Local);
	Sign->Then(Local, SetPreview);
	Sign->Wire(Preview, TEXT("Value"), SetPreview, TEXT("Preview"));
	UEdGraphNode* Shows = Sign->Set(TEXT("Shows"));
	Sign->Say(Shows, TEXT("Shows"), TEXT("1"));
	Sign->Then(Sign->Event(TEXT("SimulatedTick")), Shows);
	UEdGraphNode* More = Sign->Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Sign->Wire(Sign->Get(TEXT("Beats")), TEXT("Beats"), More, TEXT("A"));
	Sign->Say(More, TEXT("B"), TEXT("1"));
	UEdGraphNode* Beats = Sign->Set(TEXT("Beats"));
	Sign->Wire(More, TEXT("ReturnValue"), Beats, TEXT("Beats"));
	Sign->Then(Shows, Beats);
	Level->SpawnActor(Sign->Compile());
	// Its menu hears the change of each variable the match has: not of this machine's own, nor of text
	TArray<FString> Menu;
	if (const FBlueprintActionDatabase::FActionList* Actions = FBlueprintActionDatabase::Get().GetAllActions().Find(FObjectKey(Sign->Blueprint)))
	{
		for (const UBlueprintNodeSpawner* Action : *Actions)
		{
			if (Action->NodeClass == UK2Node_MatchEvent::StaticClass())
			{
				Menu.Add(Action->PrimeDefaultUiSpec(Sign->Graph).MenuName.ToString());
			}
		}
	}
	Menu.Sort();
	TestEqual(TEXT("the graph's menu has two events for each variable it can watch"), FString::Join(Menu, TEXT(", ")),
		FString(TEXT("On Beats Changed (Local), On Beats Changed (Simulated), On Shows Changed (Local), On Shows Changed (Simulated)")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	const double Until = FPlatformTime::Seconds() + 120;
	const TSharedRef<int32> Had = MakeShared<int32>(0);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Sign, Shows, Until, Had]
	{
		ASimulatedActor* Actor = nullptr;
		if (GEditor->PlayWorld)
		{
			for (TActorIterator<ASimulatedActor> It(GEditor->PlayWorld.Get(), Sign->Blueprint->GeneratedClass.Get()); It; ++It)
			{
				Actor = *It;
			}
		}
		const int32 Now = Actor ? Read<int32>(Actor, TEXT("Shows")) : 0;
		if (Now == 1 && !*Had)
		{
			IConsoleManager::Get().ProcessUserConsoleInput(TEXT("cheetah.SetSignPreview 6*7"), *GLog, Actor->GetWorld());
			TestEqual(TEXT("Dev + Local executes the Custom Event before another tick"), Read<int32>(Actor, TEXT("Preview")), 42);
			*Had = Read<int32>(Actor, TEXT("Beats"));
			Sign->Say(Shows, TEXT("Shows"), TEXT("2"));
			Sign->Compile();
			return false;
		}
		if (Now != 2 && FPlatformTime::Seconds() < Until)
		{
			return false;
		}
		AddInfo(FString::Printf(TEXT("had %d beats, shows %d, %s"), *Had, Now, Actor ? *Actor->GetClass()->GetName() : TEXT("no Actor")));
		TestTrue(TEXT("a graph compiled while Play runs is the match's"), *Had > 0 && Now == 2);
		TestTrue(TEXT("which went on, with what it had"), Actor && Read<int32>(Actor, TEXT("Beats")) > *Had);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
