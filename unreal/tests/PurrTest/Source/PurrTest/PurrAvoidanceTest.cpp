// Use RVOAvoidance of the Purr Character Movement: zombies whose Details have it go around a hero with a weight of 1, a graph
// turns it off and picks groups, and settings of it that nobody has on are said

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_MakeStruct.h"
#include "PurrBuild.h"
#include "PurrCharacterMovement.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "avoids/Passer.h"

namespace
{
	// A Blueprint that walks the way each of its Actors is given. Details: what its Movement has
	struct FPasses : FFlowDrawing
	{
		FPasses(const TCHAR* Name, TFunctionRef<void(UPurrCharacterMovement&)> Details) : FFlowDrawing(Name, ASimulatedActor::StaticClass())
		{
			USimpleConstructionScript* Parts = Blueprint->SimpleConstructionScript;
			USCS_Node* Capsule = Parts->CreateNode(UCapsuleComponent::StaticClass(), TEXT("Capsule"));
			CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCapsuleSize(34, 88);
			CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCollisionProfileName(TEXT("Pawn"));
			Parts->AddNode(Capsule);
			USCS_Node* Movement = Parts->CreateNode(UPurrCharacterMovement::StaticClass(), TEXT("Movement"));
			Details(*CastChecked<UPurrCharacterMovement>(Movement->ComponentTemplate));
			Parts->AddNode(Movement);
			Variable(TEXT("Way"), Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
			Variable(TEXT("Ticks"), Type(S::PC_Int));
			Compile();
			From(Event(TEXT("SimulatedTick")));
			Grow(TEXT("Ticks"));
			Wire(Get(TEXT("Way")), TEXT("Way"), Moves(TEXT("AddMovementInput")), TEXT("Direction"));
		}

		// A node of its Movement's, drawn next
		UEdGraphNode* Moves(const TCHAR* Name)
		{
			return Its(Call(UPurrCharacterMovement::StaticClass(), Name));
		}
		UEdGraphNode* Sets(const TCHAR* Name)
		{
			return Its(Set(Name, UPurrCharacterMovement::StaticClass()));
		}
		UEdGraphNode* Its(UEdGraphNode* Node)
		{
			Wire(Get(TEXT("Movement")), TEXT("Movement"), Node, TEXT("self"));
			return Do(Node);
		}
		UEdGraphNode* Group(const TCHAR* Which)
		{
			UEdGraphNode* Node = Add<UK2Node_MakeStruct>([](UK2Node_MakeStruct* Is) { Is->StructType = FNavAvoidanceMask::StaticStruct(); });
			Say(Node, Which, TEXT("true"));
			return Node;
		}
	};

	ASimulatedActor* Walks(UWorld* World, UClass* Class, const FVector& From, double Way)
	{
		ASimulatedActor* Made = World->SpawnActor<ASimulatedActor>(Class, From, FRotator::ZeroRotator);
		*Class->FindPropertyByName(TEXT("Way"))->ContainerPtrToValuePtr<FVector>(Made) = FVector(Way, 0, 0);
		return Made;
	}

	struct FPassed
	{
		double Nearest = MAX_dbl; // The first to each of the others, all along
		TArray<double> Aside;     // How far each went from the line it began on
	};

	FPassed Pass(UPurrMatch* Match, TConstArrayView<ASimulatedActor*> Its, int32 Ticks)
	{
		FPassed Is;
		TArray<double> Lines;
		for (const ASimulatedActor* One : Its)
		{
			Lines.Add(One->GetActorLocation().Y);
			Is.Aside.Add(0);
		}
		for (int32 Frame = 0; Frame < Ticks * 4 && Match->GetTick() < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
			for (int32 i = 0; i < Its.Num(); i++)
			{
				Is.Aside[i] = FMath::Max(Is.Aside[i], FMath::Abs(Its[i]->GetActorLocation().Y - Lines[i]));
				if (i) Is.Nearest = FMath::Min(Is.Nearest, FVector::Dist2D(Its[0]->GetActorLocation(), Its[i]->GetActorLocation()));
			}
		}
		for (int32 i = 0; i < Its.Num(); i++)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s got to %s, %.0f aside"), *Its[i]->GetName(), *Its[i]->GetActorLocation().ToCompactString(), Is.Aside[i]);
		}
		return Is;
	}

	bool Starts(UPurrMatch* Match, UWorld* World, const FDrawing& Of)
	{
		const bool bBuilt = FPurrBuild::Build(World);
		for (const UEdGraphNode* Node : Of.Graph->Nodes)
		{
			if (Node->bHasCompilerMessage) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
		}
		return bBuilt && Match->Start(FString());
	}

	void End(UPurrMatch* Match, TArray<ASimulatedActor*>& Its)
	{
		Match->Stop();
		for (ASimulatedActor* One : Its) One->Destroy();
		Its.Reset();
	}

	// Details alone say who goes around whom
	void Zombies(UPurrMatch* Match, UWorld* World)
	{
		FPasses Leader(TEXT("BP_Leader"), [](UPurrCharacterMovement& On) { On.bUseRVOAvoidance = true; On.AvoidanceWeight = 1; });
		FPasses Shambler(TEXT("BP_Shambler"), [](UPurrCharacterMovement& On) { On.bUseRVOAvoidance = true; On.AvoidanceConsiderationRadius = 400; });
		UClass* Hero = Leader.Compile();
		UClass* Zombie = Shambler.Compile();
		TArray<ASimulatedActor*> Its = { Walks(World, Hero, FVector(-600, 0, 91), 1), Walks(World, Zombie, FVector(600, 5, 91), -1), Walks(World, Zombie, FVector(700, -180, 91), -1), Walks(World, Zombie, FVector(700, 180, 91), -1) };
		Check(Starts(Match, World, Leader), TEXT("a level whose Blueprints have Use RVOAvoidance ticked builds"));
		const FPassed Is = Pass(Match, Its, 110);
		bool bPast = Its[0]->GetActorLocation().X > 300;
		for (int32 i = 1; i < Its.Num(); i++) bPast &= Its[i]->GetActorLocation().X < -200;
		Check(bPast && Is.Nearest > 68, *FString::Printf(TEXT("zombies pass a hero they walk at, %.0f cm from it at the nearest"), Is.Nearest));
		Check(Is.Aside[0] < 1 && Is.Aside[1] > 30, TEXT("and with an Avoidance Weight of 1 the hero isn't steered"));
		End(Match, Its);
	}

	// A graph's own: it's turned off in time, and groups say who
	void Graph(UPurrMatch* Match, UWorld* World)
	{
		FPasses Turns(TEXT("BP_Turns"), [](UPurrCharacterMovement& On) { On.bUseRVOAvoidance = true; });
		Turns.Variable(TEXT("Off"), FDrawing::Type(S::PC_Boolean));
		Turns.Compile();
		UEdGraphNode* If = Turns.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		Turns.Wire(Turns.Get(TEXT("Off")), TEXT("Off"), If, TEXT("Condition"));
		Turns.Do(If);
		Turns.Say(Turns.Moves(TEXT("SetAvoidanceEnabled")), TEXT("bEnable"), TEXT("false"));
		UClass* Class = Turns.Compile();
		const auto Turned = [Class](ASimulatedActor* One) { CastFieldChecked<FBoolProperty>(Class->FindPropertyByName(TEXT("Off")))->SetPropertyValue_InContainer(One, true); return One; };
		TArray<ASimulatedActor*> Its = { Walks(World, Class, FVector(-500, 0, 91), 1), Walks(World, Class, FVector(500, 0, 91), -1) };
		Check(Starts(Match, World, Turns), TEXT("a graph with Set Avoidance Enabled builds"));
		Pass(Match, Its, 100);
		Check(Its[0]->GetActorLocation().X > 200 && Its[1]->GetActorLocation().X < -200, TEXT("two that it leaves on pass each other"));
		End(Match, Its);
		Its = { Turned(Walks(World, Class, FVector(-500, 0, 91), 1)), Turned(Walks(World, Class, FVector(500, 0, 91), -1)) };
		Check(Starts(Match, World, Turns), TEXT("...and again"));
		const FPassed Is = Pass(Match, Its, 100);
		Check(Is.Aside[0] < 1 && Its[0]->GetActorLocation().X < 0 && !Its[0]->FindComponentByClass<UPurrCharacterMovement>()->bUseRVOAvoidance, TEXT("two that it turns off walk into each other, and this machine sees it off"));
		End(Match, Its);

		// One of group 3 that ignores group 5, and one of group 5 that ignores nobody: only the second makes way
		FPasses Third(TEXT("BP_Third"), [](UPurrCharacterMovement& On) { On.bUseRVOAvoidance = true; });
		Third.Variable(TEXT("Avoids"), FDrawing::Type(S::PC_Struct, FNavAvoidanceMask::StaticStruct()));
		Third.Variable(TEXT("Fifth"), FDrawing::Type(S::PC_Boolean));
		Third.Compile();
		Third.From(Third.Event(TEXT("OnSpawned")));
		Third.Wire(Third.Group(TEXT("bGroup3")), TEXT("NavAvoidanceMask"), Third.Moves(TEXT("SetAvoidanceGroupMask")), TEXT("GroupMask"));
		Third.Wire(Third.Group(TEXT("bGroup5")), TEXT("NavAvoidanceMask"), Third.Sets(TEXT("GroupsToIgnore")), TEXT("GroupsToIgnore"));
		Third.Say(Third.Sets(TEXT("AvoidanceWeight")), TEXT("AvoidanceWeight"), TEXT("0.25"));
		UEdGraphNode* Has = Third.Add<UK2Node_VariableGet>([](UK2Node_VariableGet* Node) { Node->VariableReference.SetExternalMember(TEXT("GroupsToIgnore"), UPurrCharacterMovement::StaticClass()); });
		Third.Wire(Third.Get(TEXT("Movement")), TEXT("Movement"), Has, TEXT("self"));
		Third.Wire(Has, TEXT("GroupsToIgnore"), Third.Do(Third.Set(TEXT("Avoids"))), TEXT("Avoids"));
		UEdGraphNode* Parts = Third.Add<UK2Node_BreakStruct>([](UK2Node_BreakStruct* Node) { Node->StructType = FNavAvoidanceMask::StaticStruct(); });
		Third.Wire(Third.Get(TEXT("Avoids")), TEXT("Avoids"), Parts, TEXT("NavAvoidanceMask"));
		Third.Wire(Parts, TEXT("bGroup5"), Third.Do(Third.Set(TEXT("Fifth"))), TEXT("Fifth"));
		FPasses Fifth(TEXT("BP_Fifth"), [](UPurrCharacterMovement& On) { On.bUseRVOAvoidance = true; On.AvoidanceGroup.Packed = 1 << 5; });
		UClass* Lets = Fifth.Compile();
		Its = { Walks(World, Third.Compile(), FVector(-500, 0, 91), 1), Walks(World, Lets, FVector(500, 5, 91), -1) };
		Check(Starts(Match, World, Third), TEXT("a graph that says its avoidance groups builds"));
		const FPassed Passed = Pass(Match, Its, 100);
		const UPurrCharacterMovement* Now = Its[0]->FindComponentByClass<UPurrCharacterMovement>();
		Check(Now->AvoidanceGroup.Packed == 1 << 3 && Now->GroupsToIgnore.Packed == 1 << 5 && Now->AvoidanceWeight == 0.25f && Read<FNavAvoidanceMask>(Its[0], TEXT("Avoids")).Packed == 1 << 5 && Read<bool>(Its[0], TEXT("Fifth")),
			*FString::Printf(TEXT("this machine sees the groups the graph set: in %d, not around %d, kept %d"), Now->AvoidanceGroup.Packed, Now->GroupsToIgnore.Packed, Read<FNavAvoidanceMask>(Its[0], TEXT("Avoids")).Packed));
		Check(Its[0]->GetActorLocation().X > 200 && Its[1]->GetActorLocation().X < -200 && Passed.Aside[0] < 1 && Passed.Aside[1] > 20, TEXT("only the one whose groups say so makes way"));
		End(Match, Its);
	}

	// Set, and nobody has it on
	void Quiet(UPurrMatch* Match, UWorld* World)
	{
		FPasses Idler(TEXT("BP_Idler"), [](UPurrCharacterMovement& On) { On.AvoidanceWeight = 0.8f; });
		UClass* Class = Idler.Compile();
		TArray<ASimulatedActor*> Its = { Walks(World, Class, FVector(-300, 0, 91), 1), Walks(World, Class, FVector(300, 0, 91), -1) };
		FString Said;
		{
			FListens Listens;
			Check(Starts(Match, World, Idler), TEXT("a level where nobody has Use RVOAvoidance on builds"));
			Said = Listens.Said;
		}
		Check(Said.Contains(TEXT("BP_Idler_C")) && Said.Contains(TEXT("has Avoidance Weight set, which does nothing: nobody in the match has Use RVOAvoidance on")) && !Said.Contains(TEXT("BP_Idler_C_1")), *FString::Printf(TEXT("and says what does nothing, once for the class: %s"), *Said.Left(300).Replace(TEXT("\n"), TEXT(" "))));
		const FPassed Is = Pass(Match, Its, 60);
		Check(Is.Aside[0] < 1 && Its[0]->GetActorLocation().X < 0, TEXT("and they walk into each other"));
		End(Match, Its);

		// ...and a line of code, at its place
		const auto Says = [World](const TArray<FString>& Fields)
		{
			const FPurrLevelText Text = FPurrBuild::LevelText(World, Fields);
			const FPurrSaid* One = Text.Errors.FindByPredicate([](const FPurrSaid& Each) { return Each.Text.Contains(TEXT("Use RVOAvoidance")); });
			return Text.bGood && One && !One->bError ? FString::Printf(TEXT("%s:%d %s"), *One->File, One->Line, *One->Text) : FString();
		};
		const FString Line = TEXT("avoids\tAvoidanceWeight\tE:/Game/Source/Zombie.cpp:12");
		Check(Says({ Line }).StartsWith(TEXT("E:/Game/Source/Zombie.cpp:12 AvoidanceWeight does nothing here")) && Says({ Line, TEXT("avoids\ton") }).IsEmpty(), TEXT("a line of C++ that sets it is told so, unless code turns it on"));
	}

	// The project's own C++
	void Native(UPurrMatch* Match, UWorld* World)
	{
		TArray<ASimulatedActor*> Its;
		for (int32 i = 0; i < 2; i++)
		{
			APasser* One = World->SpawnActor<APasser>(FVector(i ? 500 : -500, 0, 91), FRotator::ZeroRotator);
			One->Goal = FVector(i ? -500 : 500, 0, 0);
			One->Lane = Its.Add(One);
		}
		CastChecked<APasser>(Its[1])->Other = CastChecked<APasser>(Its[0]);
		AGrouped* Grouped = World->SpawnActor<AGrouped>(FVector(0, 800, 91), FRotator::ZeroRotator);
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level of C++ that goes around others builds"));
		Pass(Match, Its, 120);
		const APasser* One = CastChecked<APasser>(Its[0]);
		Check(One->bThere && CastChecked<APasser>(Its[1])->bThere && One->Nearest > 68 && One->Fastest < 601, *FString::Printf(TEXT("two of C++'s pass, %.0f cm apart at the nearest and %.0f a second at most"), One->Nearest, One->Fastest));
		Check(Grouped->Kept.Packed == (MIN_int32 | 4) && Grouped->Movement->AvoidanceGroup.Packed == 6, *FString::Printf(TEXT("and this machine sees the groups C++ says: %d, and %d kept"), Grouped->Movement->AvoidanceGroup.Packed, Grouped->Kept.Packed));
		Its.Add(Grouped);
		End(Match, Its);
	}
}

void CheckAvoidance(UPurrMatch* Match, UWorld* World)
{
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(30, 30, 1));
	{
		// With no C++, as the project's turns it on
		const TGuardValue<FString> Source(FPurrBuild::OtherSource, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("NoSource"))); // Which isn't there
		Quiet(Match, World);
		Zombies(Match, World);
		Graph(Match, World);
	}
	Native(Match, World);
	Floor->Destroy();
}
