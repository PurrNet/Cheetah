// A character of the match pushes a crate as Unreal's own does, and a Blueprint's body is pushed away from a point about a
// center of mass its Details move

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "PurrBody.h"
#include "PurrBuild.h"
#include "PurrCharacterMovement.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	constexpr int32 PushedFor = 120;
	const FVector PusherAt(0, 0, 91), PushedAt(150, 0, 51);

	AStaticMeshActor* Block(UWorld* World, FVector At, FVector Size)
	{
		AStaticMeshActor* Made = World->SpawnActor<AStaticMeshActor>(At, FRotator::ZeroRotator);
		Made->SetMobility(EComponentMobility::Movable);
		Made->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Made->SetActorScale3D(Size / 100);
		return Made;
	}

	// How far Unreal's own character pushes a crate of 200 kg, in a world of its own
	double PushedByUnreal(bool bLow)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->GetWorldSettings()->NotifyBeginPlay();
		World->GetWorldSettings()->NotifyMatchStarted();
		Block(World, FVector(0, 0, -50), FVector(8000, 8000, 100));
		UStaticMeshComponent* Crate = Block(World, PushedAt, FVector(100))->GetStaticMeshComponent();
		Crate->SetCollisionProfileName(TEXT("PhysicsActor"));
		Crate->SetMassOverrideInKg(NAME_None, 200);
		Crate->SetSimulatePhysics(true);
		ACharacter* Man = World->SpawnActor<ACharacter>(PusherAt, FRotator::ZeroRotator);
		Man->GetCapsuleComponent()->SetCapsuleSize(34, 88);
		UCharacterMovementComponent* Walks = Man->GetCharacterMovement();
		Walks->bRunPhysicsWithNoController = true;
		Walks->bPushForceUsingZOffset = bLow;
		Walks->SetMovementMode(MOVE_Falling);
		for (int32 Tick = 0; Tick < PushedFor; Tick++)
		{
			Walks->AddInputVector(FVector(1, 0, 0));
			GFrameCounter++;
			World->Tick(LEVELTICK_All, 1 / 60.0f);
		}
		const double Far = Crate->GetComponentLocation().X - PushedAt.X;
		for (AActor* One : FActorRange(World)) One->RouteEndPlay(EEndPlayReason::LevelTransition);
		World->DestroyWorld(true);
		World->SetPhysicsScene(nullptr);
		GEngine->DestroyWorldContext(World);
		return Far;
	}

	UClass* Pusher(const TCHAR* Name, bool bLow)
	{
		FDrawing Drawn(Name, ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = Drawn.Blueprint->SimpleConstructionScript;
		USCS_Node* Capsule = Parts->CreateNode(UCapsuleComponent::StaticClass(), TEXT("Capsule"));
		CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCapsuleSize(34, 88);
		CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCollisionProfileName(TEXT("Pawn"));
		Parts->AddNode(Capsule);
		USCS_Node* Movement = Parts->CreateNode(UPurrCharacterMovement::StaticClass(), TEXT("Movement"));
		CastChecked<UPurrCharacterMovement>(Movement->ComponentTemplate)->bPushForceUsingZOffset = bLow;
		Parts->AddNode(Movement);
		Drawn.Compile();
		UEdGraphNode* Walk = Drawn.Call(UPurrCharacterMovement::StaticClass(), TEXT("AddMovementInput"));
		Drawn.Wire(Drawn.Get(TEXT("Movement")), TEXT("Movement"), Walk, TEXT("self"));
		Drawn.Say(Walk, TEXT("Direction"), TEXT("1,0,0"));
		Drawn.Then(Drawn.Event(TEXT("SimulatedTick")), Walk);
		return Drawn.Compile();
	}

	// One with a box and a Purr Body, whose graph is drawn by Draw
	UClass* WithBody(const TCHAR* Name, TFunctionRef<void(UPurrBodyComponent*)> Set, TFunctionRef<void(FFlowDrawing&)> Draw)
	{
		FFlowDrawing Drawn(Name, ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = Drawn.Blueprint->SimpleConstructionScript;
		USCS_Node* Box = Parts->CreateNode(UBoxComponent::StaticClass(), TEXT("Box"));
		CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetBoxExtent(FVector(50));
		CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetCollisionProfileName(TEXT("PhysicsActor"));
		Parts->AddNode(Box);
		USCS_Node* Body = Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body"));
		Set(CastChecked<UPurrBodyComponent>(Body->ComponentTemplate));
		Parts->AddNode(Body);
		Draw(Drawn);
		return Drawn.Compile();
	}
}

void CheckForces(UPurrMatch* Match, UWorld* World)
{
	const double Unreals[] = { PushedByUnreal(true), PushedByUnreal(false) };
	AStaticMeshActor* Floor = Block(World, FVector(0, 0, -50), FVector(8000, 8000, 100));
	UClass* Heavy = WithBody(TEXT("BP_Heavy"), [](UPurrBodyComponent* Body) { Body->Mass = 200; }, [](FFlowDrawing&) {});
	// Pushed away from a point beside it, the farther the weaker, its weight 20 cm under its middle
	UClass* Barrel = WithBody(TEXT("BP_Barrel"), [](UPurrBodyComponent* Body)
	{
		Body->GravityScale = 0;
		Body->CenterOfMassOffset = FVector(0, 0, -20);
		Body->bLockXRotation = Body->bLockYRotation = Body->bLockZRotation = true;
	}, [](FFlowDrawing& Drawn)
	{
		Drawn.Variable(TEXT("Middle"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		Drawn.Variable(TEXT("Goes"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		Drawn.Compile();
		Drawn.From(Drawn.Event(TEXT("SimulatedTick")));
		UEdGraphNode* Push = Drawn.Do(Drawn.Call(UPurrBodyComponent::StaticClass(), TEXT("AddRadialForce")));
		Drawn.Wire(Drawn.Get(TEXT("Body")), TEXT("Body"), Push, TEXT("self"));
		Drawn.Say(Push, TEXT("Origin"), TEXT("0,3000,500"));
		Drawn.Say(Push, TEXT("Radius"), TEXT("500"));
		Drawn.Say(Push, TEXT("Strength"), TEXT("100"));
		Drawn.Say(Push, TEXT("Falloff"), TEXT("RIF_Linear"));
		Drawn.Say(Push, TEXT("bAccelChange"), TEXT("true"));
		for (const TPair<const TCHAR*, const TCHAR*>& One : { TPair<const TCHAR*, const TCHAR*>(TEXT("GetCenterOfMass"), TEXT("Middle")), TPair<const TCHAR*, const TCHAR*>(TEXT("GetPhysicsLinearVelocityAtPoint"), TEXT("Goes")) })
		{
			UEdGraphNode* Is = Drawn.Call(UPurrBodyComponent::StaticClass(), One.Key);
			Drawn.Wire(Drawn.Get(TEXT("Body")), TEXT("Body"), Is, TEXT("self"));
			Drawn.Wire(Is, TEXT("ReturnValue"), Drawn.Do(Drawn.Set(One.Value)), One.Value);
		}
	});
	// Two that fall slowly, of which one turns its gravity off and on again
	const auto Slow = [](UPurrBodyComponent* Body) { Body->GravityScale = 0.25f; };
	UClass* Feather = WithBody(TEXT("BP_Feather"), Slow, [](FFlowDrawing&) {});
	UClass* Balloon = WithBody(TEXT("BP_Balloon"), Slow, [](FFlowDrawing& Drawn)
	{
		Drawn.Compile();
		Drawn.From(Drawn.Event(TEXT("SimulatedTick")));
		for (const TCHAR* On : { TEXT("false"), TEXT("true") })
		{
			UEdGraphNode* Turn = Drawn.Do(Drawn.Call(UPurrBodyComponent::StaticClass(), TEXT("SetEnableGravity")));
			Drawn.Wire(Drawn.Get(TEXT("Body")), TEXT("Body"), Turn, TEXT("self"));
			Drawn.Say(Turn, TEXT("bGravityEnabled"), On);
		}
	});
	// Three that spin as fast as they may: by the project's Max Angular Velocity, by their Details', and by what their graph sets
	const auto Top = [](const TCHAR* Name, float Own, const TCHAR* Sets)
	{
		return WithBody(Name, [Own](UPurrBodyComponent* Body)
		{
			Body->GravityScale = 0;
			Body->bOverrideMaxAngularVelocity = Own > 0;
			Body->MaxAngularVelocity = Own;
		}, [Sets](FFlowDrawing& Drawn)
		{
			Drawn.Variable(TEXT("Turns"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
			Drawn.Compile();
			Drawn.From(Drawn.Event(TEXT("SimulatedTick")));
			UEdGraphNode* Is = Drawn.Call(UPurrBodyComponent::StaticClass(), TEXT("GetPhysicsAngularVelocityInDegrees"));
			Drawn.Wire(Drawn.Get(TEXT("Body")), TEXT("Body"), Is, TEXT("self"));
			Drawn.Wire(Is, TEXT("ReturnValue"), Drawn.Do(Drawn.Set(TEXT("Turns"))), TEXT("Turns"));
			if (Sets)
			{
				UEdGraphNode* Limit = Drawn.Do(Drawn.Call(UPurrBodyComponent::StaticClass(), TEXT("SetPhysicsMaxAngularVelocityInDegrees")));
				Drawn.Wire(Drawn.Get(TEXT("Body")), TEXT("Body"), Limit, TEXT("self"));
				Drawn.Say(Limit, TEXT("NewMaxAngVel"), Sets);
			}
			UEdGraphNode* Spin = Drawn.Do(Drawn.Call(UPurrBodyComponent::StaticClass(), TEXT("SetPhysicsAngularVelocityInDegrees")));
			Drawn.Wire(Drawn.Get(TEXT("Body")), TEXT("Body"), Spin, TEXT("self"));
			Drawn.Say(Spin, TEXT("NewVelocity"), TEXT("0,0,9000"));
		});
	};
	UClass* Tops[] = { Top(TEXT("BP_Top"), 0, nullptr), Top(TEXT("BP_TopOfItsOwn"), 720, nullptr), Top(TEXT("BP_TopThatSets"), 720, TEXT("360")) };
	const FVector Beside(0, 1000, 0);
	ASimulatedActor* Men[] = { World->SpawnActor<ASimulatedActor>(Pusher(TEXT("BP_PushesLow"), true), PusherAt, FRotator::ZeroRotator),
		World->SpawnActor<ASimulatedActor>(Pusher(TEXT("BP_Pushes"), false), PusherAt + Beside, FRotator::ZeroRotator) };
	ASimulatedActor* Crates[] = { World->SpawnActor<ASimulatedActor>(Heavy, PushedAt, FRotator::ZeroRotator), World->SpawnActor<ASimulatedActor>(Heavy, PushedAt + Beside, FRotator::ZeroRotator) };
	ASimulatedActor* Pushed = World->SpawnActor<ASimulatedActor>(Barrel, FVector(100, 3000, 500), FRotator::ZeroRotator);
	const FVector High(0, -2000, 6000);
	ASimulatedActor* Falling[] = { World->SpawnActor<ASimulatedActor>(Feather, High, FRotator::ZeroRotator), World->SpawnActor<ASimulatedActor>(Balloon, High - Beside, FRotator::ZeroRotator) };
	ASimulatedActor* Spinning[3];
	for (int32 k = 0; k < 3; k++) Spinning[k] = World->SpawnActor<ASimulatedActor>(Tops[k], FVector(-3000, 500 * k, 3000), FRotator::ZeroRotator);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with a character and what it pushes builds"));
	for (int32 Frame = 0; Frame < 400 && Match->GetTick() < PushedFor; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	for (int32 k = 0; k < 2; k++)
	{
		const double Went = Crates[k]->GetActorLocation().X - PushedAt.X;
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      pushed %s, a crate of 200 kg goes %.0f cm in Unreal and %.0f in the match, before a character at %.0f"), k ? TEXT("where it's met") : TEXT("low down"), Unreals[k], Went,
			Men[k]->GetActorLocation().X);
		Check(Unreals[k] > 300 && FMath::IsNearlyEqual(Went, Unreals[k], Unreals[k] * 0.25), k ? TEXT("and where it's met, as Unreal's does by default") : TEXT("a character pushes a crate as far as Unreal's own does"));
	}
	const auto Has = [](const AActor* Of, const TCHAR* Name) { return *Of->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<FVector>(Of); };
	const auto Is = [&Has, Pushed](const TCHAR* Name) { return Has(Pushed, Name); };
	const double Spins[] = { Has(Spinning[0], TEXT("Turns")).Z, Has(Spinning[1], TEXT("Turns")).Z, Has(Spinning[2], TEXT("Turns")).Z };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      three bodies spin at %.1f, %.1f and %.1f degrees a second at most"), Spins[0], Spins[1], Spins[2]);
	Check(FMath::IsNearlyEqual(Spins[0], double(UPhysicsSettings::Get()->MaxAngularVelocity), 1.0), TEXT("a body spins as fast as the project's Max Angular Velocity"));
	Check(FMath::IsNearlyEqual(Spins[1], 720.0, 0.5) && FMath::IsNearlyEqual(Spins[2], 360.0, 0.5), TEXT("or its own, in its Details or as its graph sets it"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the barrel is at %s, centered at %s, going at %s"), *Pushed->GetActorLocation().ToString(), *Is(TEXT("Middle")).ToString(), *Is(TEXT("Goes")).ToString());
	Check(Is(TEXT("Goes")).X > 80 && Is(TEXT("Goes")).Z < -5, TEXT("a Blueprint's body is pushed away from a point, from where its Details center its weight"));
	const double Under = Pushed->GetActorLocation().Z - Is(TEXT("Middle")).Z;
	Check(FMath::IsNearlyEqual(Under, 20.0, 1.0), TEXT("which its graph reads"));
	const double Fell[] = { High.Z - Falling[0]->GetActorLocation().Z, High.Z - Falling[1]->GetActorLocation().Z };
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      with a quarter of the gravity one falls %.0f cm, and %.0f where its graph turns it off and on"), Fell[0], Fell[1]);
	Check(Fell[0] > 50 && FMath::IsNearlyEqual(Fell[0], Fell[1], 1.0), TEXT("gravity turned on again pulls as hard as its Details say"));
	Match->Stop();
	for (ASimulatedActor* One : Spinning) One->Destroy();
	for (AActor* One : TArray<AActor*>{ Men[0], Men[1], Crates[0], Crates[1], Pushed, Falling[0], Falling[1], Floor }) One->Destroy();
}
