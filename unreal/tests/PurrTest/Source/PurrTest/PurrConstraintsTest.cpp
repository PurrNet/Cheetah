// Physics Constraints that simulated code holds, drives and breaks (compiler/unreal/tests/constraints): the same C++ is run
// by Unreal, on Actors its own physics simulates in a world of theirs, and by the match. Then a Blueprint's own, by a graph
// and in a class a graph spawns

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "PurrBody.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrTestCheck.h"
#include "constraints/Hinged.h"

namespace
{
	constexpr int32 HeldFor = 470; // Ticks
	const FVector HatchAt(0, 1000, 110), TurnedAt(0, 3000, 110), RailAt(0, -1000, 500), NeckAt(0, -2000, 500), BaseAt(0, -3000, 50), WinchAt(0, 0, 150);

	// What a level has of them. Joined: that a Joiner's code spawns its first hatch, which Unreal has no way to
	struct FHeldRig
	{
		AStaticMeshActor* Floor = nullptr;
		AJoiner* Joiner = nullptr;
		AHatch* Hatches[2] = {};
		AElevator* Lift = nullptr;
		AGazer* Gazers[2] = {};
		ACargo* Base = nullptr;
		AWinch* Winch = nullptr;

		void Make(UWorld* World, bool bJoined)
		{
			Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
			Floor->SetMobility(EComponentMobility::Movable);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			Floor->SetActorScale3D(FVector(100, 100, 1));
			if (bJoined)
			{
				Joiner = World->SpawnActor<AJoiner>(HatchAt, FRotator::ZeroRotator);
			}
			else
			{
				Hatches[0] = World->SpawnActor<AHatch>(HatchAt, FRotator::ZeroRotator);
			}
			Hatches[1] = World->SpawnActor<AHatch>(TurnedAt, FRotator(0, 40, 0));
			Lift = World->SpawnActor<AElevator>(RailAt, FRotator(20, 0, 0)); // Its rail leans
			Gazers[0] = World->SpawnActor<AGazer>(NeckAt, FRotator::ZeroRotator);
			// One held by another Actor, which the level says and its class doesn't
			Base = World->SpawnActor<ACargo>(BaseAt, FRotator::ZeroRotator);
			Gazers[1] = World->SpawnActor<AGazer>(BaseAt + FVector(0, 0, 100), FRotator::ZeroRotator);
			Gazers[1]->Neck->ConstraintActor2 = Base;
			Winch = World->SpawnActor<AWinch>(WinchAt, FRotator::ZeroRotator);
			Winch->Crate = World->SpawnActor<ACargo>(FVector(0, 0, 50), FRotator::ZeroRotator);
		}

		TArray<ACargo*> Bodies() const { return { Hatches[0], Hatches[1], Lift, Gazers[0], Gazers[1], Base, Winch->Crate }; }

		void End()
		{
			for (AActor* One : TArray<AActor*>{ Floor, Joiner, Hatches[1], Lift, Gazers[0], Gazers[1], Base, Winch->Crate, Winch })
			{
				if (One) One->Destroy();
			}
		}
	};

	// What each was as its code had run so many times
	struct FHeldPast
	{
		TMap<int32, TArray<FTransform>> Places;
		TMap<int32, FVector4> Reads; // The hatches' angles, and the winch's pull
		FVector Pull = FVector::ZeroVector, Hangs = FVector::ZeroVector, Bends = FVector::ZeroVector; // What the winch and the turned hatch were held by

		void Keep(const FHeldRig& Rig, int32 Tick)
		{
			TArray<FTransform>& Now = Places.FindOrAdd(Tick);
			Now.Reset();
			for (const ACargo* One : Rig.Bodies()) Now.Add(One ? One->GetActorTransform() : FTransform::Identity);
			Reads.Add(Tick, FVector4(Rig.Hatches[0] ? Rig.Hatches[0]->Angle : 0, Rig.Hatches[1]->Angle, 0, 0));
			Pull = Rig.Winch->Pull;
			Hangs = Rig.Hatches[1]->Pull;
			Bends = Rig.Hatches[1]->Bend;
		}
	};

	FHeldPast HeldByUnreal()
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->GetWorldSettings()->NotifyBeginPlay();
		World->GetWorldSettings()->NotifyMatchStarted();
		FHeldRig Rig;
		Rig.Make(World, false);
		for (ACargo* One : Rig.Bodies())
		{
			One->Box->SetMassOverrideInKg(NAME_None, One->Body->Mass);
			One->Box->SetLinearDamping(0);
			One->Box->SetAngularDamping(0);
			One->Box->SetSimulatePhysics(true);
		}
		Rig.Gazers[1]->Neck->InitComponentConstraint(); // Its other Actor was named once it was there
		FHeldPast Out;
		for (int32 Tick = 1; Tick <= HeldFor; Tick++)
		{
			for (AHatch* One : Rig.Hatches) One->Swing();
			Rig.Lift->Ride();
			for (AGazer* One : Rig.Gazers) One->Look();
			Rig.Winch->Work();
			for (ACargo* One : Rig.Bodies()) One->Box->WakeAllRigidBodies(); // What sleeps stays so in Unreal, whatever its constraint is told
			GFrameCounter++;
			World->Tick(LEVELTICK_All, 1 / 60.0f);
			Out.Keep(Rig, Tick);
		}
		for (AActor* One : FActorRange(World)) One->RouteEndPlay(EEndPlayReason::LevelTransition);
		World->DestroyWorld(true);
		World->SetPhysicsScene(nullptr);
		GEngine->DestroyWorldContext(World);
		return Out;
	}

	// A door whose graph hangs it on its hinge and swings it (bByGraph), or whose Details do
	UClass* Swings(const TCHAR* Name, bool bByGraph)
	{
		FFlowDrawing Drawn(Name, ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = Drawn.Blueprint->SimpleConstructionScript;
		USCS_Node* Box = Parts->CreateNode(UBoxComponent::StaticClass(), TEXT("Box"));
		CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetBoxExtent(FVector(50, 5, 100));
		CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Parts->AddNode(Box);
		USCS_Node* Body = Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body"));
		UPurrBodyComponent* Weighs = CastChecked<UPurrBodyComponent>(Body->ComponentTemplate);
		Weighs->Mass = 200;
		Weighs->LinearDamping = Weighs->AngularDamping = 0;
		Parts->AddNode(Body);
		USCS_Node* Hinge = Parts->CreateNode(UPhysicsConstraintComponent::StaticClass(), TEXT("Hinge"));
		UPhysicsConstraintComponent* Is = CastChecked<UPhysicsConstraintComponent>(Hinge->ComponentTemplate);
		Is->SetRelativeLocation(FVector(-50, 0, 0));
		Is->ConstraintInstance.SetDisableCollision(true);
		Is->ConstraintInstance.SetAngularTwistLimit(ACM_Locked, 0);
		Is->ConstraintInstance.SetAngularSwing2Limit(ACM_Locked, 0);
		Is->ConstraintInstance.SetAngularSwing1Limit(ACM_Limited, 90);
		Is->ConstraintInstance.SetAngularDriveAccelerationMode(false);
		Box->AddChildNode(Hinge);
		Drawn.Variable(TEXT("Angle"), FDrawing::Type(S::PC_Real));
		Drawn.Variable(TEXT("Pull"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		Drawn.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		Drawn.Compile();
		auto Its = [&Drawn](const TCHAR* Function)
		{
			UEdGraphNode* Node = Drawn.Call(UPhysicsConstraintComponent::StaticClass(), Function);
			Drawn.Wire(Drawn.Get(TEXT("Hinge")), TEXT("Hinge"), Node, TEXT("self"));
			return Node;
		};
		if (bByGraph)
		{
			Drawn.From(Drawn.Event(TEXT("OnSpawned")));
			UEdGraphNode* Holds = Drawn.Do(Its(TEXT("SetConstrainedComponents")));
			Drawn.Wire(Drawn.Get(TEXT("Box")), TEXT("Box"), Holds, TEXT("Component1"));
			Drawn.Say(Drawn.Do(Its(TEXT("SetAngularDriveMode"))), TEXT("DriveMode"), TEXT("TwistAndSwing"));
			UEdGraphNode* Pulls = Drawn.Do(Its(TEXT("SetAngularVelocityDriveTwistAndSwing")));
			Drawn.Say(Pulls, TEXT("bEnableSwingDrive"), TEXT("true"));
			Drawn.Say(Drawn.Do(Its(TEXT("SetAngularDriveParams"))), TEXT("VelocityStrength"), TEXT("10000000"));
			UEdGraphNode* Fast = Drawn.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeVector")); // Its pin takes a wire alone
			Drawn.Say(Fast, TEXT("Z"), TEXT("0.125"));
			Drawn.Wire(Fast, TEXT("ReturnValue"), Drawn.Do(Its(TEXT("SetAngularVelocityTarget"))), TEXT("InVelTarget"));
		}
		else
		{
			Is->ComponentName1.ComponentName = TEXT("Box");
			Is->ConstraintInstance.SetAngularDriveMode(EAngularDriveMode::TwistAndSwing);
			Is->ConstraintInstance.SetAngularVelocityDriveTwistAndSwing(false, true);
			Is->ConstraintInstance.SetAngularDriveParams(0, 1e7f, 0);
			Is->ConstraintInstance.SetAngularVelocityTarget(FVector(0, 0, 0.125f));
		}
		Drawn.From(Drawn.Event(TEXT("SimulatedTick")));
		Drawn.Grow(TEXT("Ticks"));
		Drawn.Keep(TEXT("Angle"), Its(TEXT("GetCurrentSwing1")));
		UEdGraphNode* Force = Its(TEXT("GetConstraintForce"));
		if (Force->FindPin(S::PN_Execute, EGPD_Input))
		{
			Drawn.Do(Force);
		}
		Drawn.Wire(Force, TEXT("OutLinearForce"), Drawn.Do(Drawn.Set(TEXT("Pull"))), TEXT("Pull"));
		return Drawn.Compile();
	}

	template <typename T>
	T* FirstOf(UWorld* World, UClass* Class = T::StaticClass())
	{
		TActorIterator<T> It(World, Class);
		return It ? *It : nullptr;
	}
}

void CheckConstraints(UPurrMatch* Match, UWorld* World)
{
	const FHeldPast Unreals = HeldByUnreal();
	FHeldRig Rig;
	Rig.Make(World, true);
	UClass* const Hung = Swings(TEXT("BP_Hung"), false);
	FFlowDrawing Hangs(TEXT("BP_Hangs"), ASimulatedActor::StaticClass());
	Hangs.From(Hangs.Event(TEXT("OnSpawned")));
	UEdGraphNode* Spawn = Hangs.Do(Hangs.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSpawn")));
	FDrawing::Choose(Spawn, TEXT("Class"), Hung);
	FDrawing::Say(Spawn, TEXT("Location"), TEXT("0,5000,110"));
	AActor* Hanger = World->SpawnActor<AActor>(Hangs.Compile());
	AActor* Drawn = World->SpawnActor<AActor>(Swings(TEXT("BP_Swings"), true), FVector(0, 4000, 110), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code holds and drives Physics Constraints builds"));
	FHeldPast Ours;
	TMap<int32, FTransform> Graphs, Spawned;
	for (int32 Frame = 0; Frame < 900 && Rig.Winch->Ticks < HeldFor; Frame++)
	{
		Match->Advance(1 / 60.0f);
		Rig.Hatches[0] = Rig.Joiner->Made;
		Ours.Keep(Rig, Rig.Winch->Ticks);
		Graphs.Add(Read<int32>(Drawn, TEXT("Ticks")), Drawn->GetActorTransform());
		if (const AActor* One = FirstOf<AActor>(World, Hung)) Spawned.Add(Read<int32>(One, TEXT("Ticks")), One->GetActorTransform());
	}

	// Who, when, how far off it may be, in centimeters and degrees, and the tick its way is counted from, if not from the world's
	// middle: what falls lands some centimeters from where Unreal's does
	struct FThen { const TCHAR* Says; int32 Who, Tick; double Off, Aside; int32 Since = 0; };
	const FThen All[] =
	{
		{ TEXT("a door that code spawns is swung on its own hinge by a motor"), 0, 60, 3, 2 },
		{ TEXT("to the limit its code sets"), 0, 180, 2, 2 },
		{ TEXT("a spring takes it back"), 0, 360, 2, 2 },
		{ TEXT("and a new limit stops it"), 0, 420, 2, 2 },
		{ TEXT("one that the level has turned swings from there"), 1, 60, 3, 2 },
		{ TEXT("as far"), 1, 180, 2, 2 },
		{ TEXT("a lift is sent up a rail that leans"), 2, 180, 2, 1 },
		{ TEXT("and down to its end"), 2, 400, 2, 1 },
		{ TEXT("and locked where it was made"), 2, 460, 2, 1 },
		{ TEXT("a head looks where SLERP turns it"), 3, 199, 1, 2 },
		{ TEXT("and elsewhere"), 3, 400, 1, 2 },
		{ TEXT("one held by another Actor of the level's looks from that"), 4, 199, 2, 2 },
		{ TEXT("and elsewhere"), 4, 400, 2, 2 },
		{ TEXT("a winch lifts the crate it was given"), 6, 180, 2, 2 },
		{ TEXT("and lifts it again from where that fell to"), 6, 380, 2, 5, 299 },
	};
	for (const FThen& One : All)
	{
		const TArray<FTransform>* const A = Unreals.Places.Find(One.Tick), * const B = Ours.Places.Find(One.Tick);
		const TArray<FTransform>* const Since = Unreals.Places.Find(One.Since), * const OursSince = Ours.Places.Find(One.Since);
		if (!A || !B || (One.Since && (!Since || !OursSince)))
		{
			Check(false, *FString::Printf(TEXT("%s: %d ticks were shown"), One.Says, One.Tick));
			continue;
		}
		FTransform Its = (*A)[One.Who], Is = (*B)[One.Who];
		if (One.Since)
		{
			Its.AddToTranslation(-(*Since)[One.Who].GetLocation());
			Is.AddToTranslation(-(*OursSince)[One.Who].GetLocation());
		}
		const double Off = FVector::Dist(Its.GetLocation(), Is.GetLocation()), Aside = FMath::RadiansToDegrees(Its.GetRotation().AngularDistance(Is.GetRotation()));
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at %d: %s %s in Unreal, %s %s in the match: %.2f cm and %.2f degrees apart"), One.Tick, *Its.GetLocation().ToString(), *Its.Rotator().ToString(), *Is.GetLocation().ToString(),
			*Is.Rotator().ToString(), Off, Aside);
		Check(Off < One.Off && Aside < One.Aside, *FString::Printf(TEXT("%s, as Unreal's own is"), One.Says));
	}
	const FVector4 A = Unreals.Reads.FindRef(180), B = Ours.Reads.FindRef(180);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      read %.2f and %.2f in Unreal, %.2f and %.2f in the match; pulled by %s in Unreal, %s in the match"), A.X, A.Y, B.X, B.Y, *Unreals.Pull.ToString(), *Ours.Pull.ToString());
	Check(FMath::IsNearlyEqual(A.X, 90, 2) && FMath::IsNearlyEqual(A.X, B.X, 2) && FMath::IsNearlyEqual(A.Y, B.Y, 2), TEXT("Get Current Swing 1 reads what Unreal's does"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a door hangs by %s and turns by %s in Unreal, by %s and %s in the match"), *Unreals.Hangs.ToString(), *Unreals.Bends.ToString(), *Ours.Hangs.ToString(), *Ours.Bends.ToString());
	const auto Near = [](const FVector& Its, const FVector& Is) { return !Its.IsZero() && FVector::Dist(Its, Is) < 0.05 * Its.Size(); };
	// Unreal's force points either way, and turns round from one tick to the next as a door hangs still. Its torque doesn't
	const auto Along = [&Near](const FVector& Its, const FVector& Is) { return Near(Its, Is) || Near(-Its, Is); };
	Check(Along(Unreals.Pull, Ours.Pull) && Along(Unreals.Hangs, Ours.Hangs) && Near(Unreals.Bends, Ours.Bends), TEXT("and Get Constraint Force the force and the torque Unreal's does"));
	Check(Ours.Pull.Z > 0 && Ours.Hangs.Z > 0, TEXT("the force that its first Actor is held by, always"));
	Check(Rig.Winch->Snaps == 1, TEXT("one that breaks by its threshold is heard by the Actor that held by it"));
	for (const TPair<const TCHAR*, TMap<int32, FTransform>*>& One : { TPair<const TCHAR*, TMap<int32, FTransform>*>(TEXT("a Blueprint's graph hangs it on its hinge and swings it as C++ does"), &Graphs),
		TPair<const TCHAR*, TMap<int32, FTransform>*>(TEXT("and one a graph spawns swings on its own, by its Details"), &Spawned) })
	{
		bool bSame = true;
		for (const int32 Tick : { 60, 180 })
		{
			const FTransform Is = One.Value->FindRef(Tick), Its = Ours.Places.Contains(Tick) ? Ours.Places[Tick][0] : FTransform::Identity;
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at %d: %s %s, and C++'s %s %s"), Tick, *Is.GetLocation().ToString(), *Is.Rotator().ToString(), *Its.GetLocation().ToString(), *Its.Rotator().ToString());
			bSame &= FMath::IsNearlyEqual(Is.GetLocation().X, Its.GetLocation().X, 2) && Is.GetRotation().AngularDistance(Its.GetRotation()) < 0.04;
		}
		Check(bSame, One.Key);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a graph reads %.2f, and %s"), Read<double>(Drawn, TEXT("Angle")), *Read<FVector>(Drawn, TEXT("Pull")).ToString());
	Check(FMath::IsNearlyEqual(Read<double>(Drawn, TEXT("Angle")), 90, 2) && FMath::IsNearlyEqual(Read<FVector>(Drawn, TEXT("Pull")).Z, 200 * 980 / 60.0, 50), TEXT("which reads its angle and what holds it"));
	Match->Stop();
	Rig.End();
	Hanger->Destroy();
	Drawn->Destroy();
}
