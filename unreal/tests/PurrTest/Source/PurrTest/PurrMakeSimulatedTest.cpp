// Make Simulated: Unreal's Simulate Physics made the match's, on Unreal's own Actors, a Blueprint's and a simulated one

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/Selection.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/PhysicsConstraintActor.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "PurrBody.h"
#include "PurrBuild.h"
#include "PurrMakeSimulated.h"
#include "Simulated.h"
#include "Tests/AutomationEditorCommon.h"
#include "ToolMenus.h"
#include "runs/Counter.h"

namespace
{
	AStaticMeshActor* Crate(UWorld* Level, const TCHAR* Name, const FVector& At, float Mass)
	{
		AStaticMeshActor* Made = Level->SpawnActor<AStaticMeshActor>(At, FRotator(0, 30, 0));
		UStaticMeshComponent* Mesh = Made->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		if (Mass > 0)
		{
			Mesh->SetSimulatePhysics(true);
			Mesh->SetMassOverrideInKg(NAME_None, Mass);
			Mesh->SetLinearDamping(0.5f);
			Mesh->SetEnableGravity(false);
			Mesh->BodyInstance.DOFMode = EDOFMode::XYPlane;
		}
		Made->SetActorLabel(Name);
		return Made;
	}

	AActor* Named(UWorld* Level, const TCHAR* Name)
	{
		for (TActorIterator<AActor> Actor(Level); Actor; ++Actor)
		{
			if (Actor->GetActorLabel() == Name) return *Actor;
		}
		return nullptr;
	}

	const UPurrBodyComponent* BodyOf(UWorld* Level, const TCHAR* Name)
	{
		const AActor* Actor = Named(Level, Name);
		return Actor && Actor->IsA<ASimulatedActor>() ? Actor->FindComponentByClass<UPurrBodyComponent>() : nullptr;
	}

	bool Falls(UWorld* Level, const TCHAR* Name)
	{
		const AActor* Actor = Named(Level, Name);
		TInlineComponentArray<UPrimitiveComponent*> Parts(Actor);
		return Parts.ContainsByPredicate([](const UPrimitiveComponent* One) { return One->BodyInstance.bSimulatePhysics; });
	}

	bool Offers(AActor* Of)
	{
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Of, true, false);
		UToolMenu* Menu = UToolMenus::Get()->GenerateMenu("LevelEditor.ActorContextMenu", FToolMenuContext());
		FToolMenuSection* Section = Menu ? Menu->FindSection("PurrNet") : nullptr;
		return Section && Section->FindEntry("MakeSimulated");
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrMakeSimulatedTest, "Purr.MakeSimulated", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrMakeSimulatedTest::RunTest(const FString&)
{
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	AActor* One = Crate(Level, TEXT("One"), FVector(100, 0, 50), 40);
	One->SetActorScale3D(FVector(2));
	AActor* Two = Crate(Level, TEXT("Two"), FVector(400, 0, 50), 40);
	Crate(Level, TEXT("Rider"), FVector(400, 0, 150), 0)->AttachToActor(Two, FAttachmentTransformRules::KeepWorldTransform);
	AActor* Heavy = Crate(Level, TEXT("Heavy"), FVector(800, 0, 50), 90);
	AActor* Floor = Crate(Level, TEXT("Floor"), FVector(0, 0, 0), 0);
	AActor* Other = Crate(Level, TEXT("Other"), FVector(1200, 0, 50), 7);
	Crate(Level, TEXT("Alone"), FVector(1600, 0, 50), 7);
	APhysicsConstraintActor* Hinge = Level->SpawnActor<APhysicsConstraintActor>(FVector(1000, 0, 50), FRotator::ZeroRotator);
	Hinge->GetConstraintComp()->ConstraintActor1 = Heavy;
	Hinge->GetConstraintComp()->ConstraintActor2 = Other;

	UBlueprint* Ball = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), CreatePackage(TEXT("/Game/Simulated/BP_Ball")), TEXT("BP_Ball"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	USCS_Node* Round = Ball->SimpleConstructionScript->CreateNode(USphereComponent::StaticClass(), TEXT("Round"));
	USphereComponent* Sphere = CastChecked<USphereComponent>(Round->ComponentTemplate);
	Sphere->SetCollisionProfileName(TEXT("PhysicsActor"));
	Sphere->BodyInstance.bSimulatePhysics = true;
	Sphere->BodyInstance.AngularDamping = 3;
	Sphere->BodyInstance.bOverrideMaxAngularVelocity = true;
	Sphere->BodyInstance.MaxAngularVelocity = 90;
	Ball->SimpleConstructionScript->AddNode(Round);
	FKismetEditorUtilities::CompileBlueprint(Ball);
	AActor* Rolls = Level->SpawnActor<AActor>(Ball->GeneratedClass, FVector(0, 500, 100), FRotator::ZeroRotator);
	Rolls->SetActorLabel(TEXT("Rolls"));
	Level->SpawnActor<AActor>(Ball->GeneratedClass, FVector(0, 900, 100), FRotator::ZeroRotator)->SetActorLabel(TEXT("Rolls Too"));

	AActor* Counts = Level->SpawnActor<ACounter>();
	Counts->SetActorLabel(TEXT("Counts"));
	USphereComponent* Its = NewObject<USphereComponent>(Counts, TEXT("Its"), RF_Transactional);
	Counts->GetRootComponent() ? Its->SetupAttachment(Counts->GetRootComponent()) : (void)Counts->SetRootComponent(Its);
	Its->BodyInstance.bSimulatePhysics = true;
	Its->BodyInstance.COMNudge = FVector(0, 0, -20);
	Counts->AddInstanceComponent(Its);
	Its->RegisterComponent();

	TestTrue(TEXT("a right-click on a crate that falls offers it"), Offers(One));
	TestTrue(TEXT("on its constraint too"), Offers(Hinge));
	TestFalse(TEXT("on a floor it isn't there"), Offers(Floor));

	const FTransform Stood = One->GetActorTransform();
	const int32 Made = PurrMakeSimulated::Make({ One, Two, Heavy, Floor, Rolls, Counts });
	TestEqual(TEXT("six were asked for or tied to one, and the floor isn't one"), Made, 6);
	const UPurrBodyComponent* First = BodyOf(Level, TEXT("One"));
	if (!TestNotNull(TEXT("a crate is the match's, by its name"), First))
	{
		return false;
	}
	TestTrue(TEXT("with its mass, damping and gravity"), First->Mass == 40 && First->LinearDamping == 0.5f && First->GravityScale == 0);
	TestTrue(TEXT("held in its plane"), First->bLockZTranslation && First->bLockXRotation && First->bLockYRotation && !First->bLockXTranslation && !First->bLockYTranslation && !First->bLockZRotation);
	TestTrue(FString::Printf(TEXT("where it stood: %s and %s"), *First->GetOwner()->GetActorTransform().ToString(), *Stood.ToString()), First->GetOwner()->GetActorTransform().Equals(Stood, 0.01f));
	TestTrue(TEXT("and in no plane of the project's besides"), First->Plane == EPurrPlane::None);
	TestTrue(TEXT("one that never chose is held as the project says"), BodyOf(Level, TEXT("Rolls")) && BodyOf(Level, TEXT("Rolls"))->Plane == EPurrPlane::Project);
	TestTrue(TEXT("two alike are one Blueprint"), Named(Level, TEXT("Two"))->GetClass() == First->GetOwner()->GetClass());
	TestTrue(TEXT("and one that isn't has its own"), BodyOf(Level, TEXT("Heavy")) && BodyOf(Level, TEXT("Heavy"))->Mass == 90 && Named(Level, TEXT("Heavy"))->GetClass() != First->GetOwner()->GetClass());
	TestTrue(TEXT("what was on it still is"), Named(Level, TEXT("Rider"))->GetAttachParentActor() == Named(Level, TEXT("Two")));
	TestTrue(TEXT("what a constraint ties to one came with it"), BodyOf(Level, TEXT("Other")) != nullptr);
	TestTrue(TEXT("and the constraint holds both"), Hinge->GetConstraintComp()->ConstraintActor1 == Named(Level, TEXT("Heavy")) && Hinge->GetConstraintComp()->ConstraintActor2 == Named(Level, TEXT("Other")));
	TestTrue(TEXT("a Blueprint's is made in the Blueprint, for each of it"), BodyOf(Level, TEXT("Rolls")) && BodyOf(Level, TEXT("Rolls Too")) && BodyOf(Level, TEXT("Rolls Too"))->AngularDamping == 3);
	TestTrue(TEXT("which spins no faster than it did, and one with no limit of its own as fast as the project says"), BodyOf(Level, TEXT("Rolls Too")) && BodyOf(Level, TEXT("Rolls Too"))->bOverrideMaxAngularVelocity
		&& BodyOf(Level, TEXT("Rolls Too"))->MaxAngularVelocity == 90 && !First->bOverrideMaxAngularVelocity);
	TestTrue(TEXT("a simulated Actor's where it stands, its weight as low"), BodyOf(Level, TEXT("Counts")) && Named(Level, TEXT("Counts"))->GetClass() == ACounter::StaticClass()
		&& BodyOf(Level, TEXT("Counts"))->CenterOfMassOffset.Equals(FVector(0, 0, -20)));
	for (const TCHAR* Name : { TEXT("One"), TEXT("Two"), TEXT("Heavy"), TEXT("Other"), TEXT("Rolls"), TEXT("Rolls Too"), TEXT("Counts") })
	{
		TestFalse(FString::Printf(TEXT("%s has no Simulate Physics of Unreal's left"), Name), Falls(Level, Name));
	}
	TestTrue(TEXT("one that wasn't asked for is as it was"), Falls(Level, TEXT("Alone")) && Named(Level, TEXT("Alone"))->IsA<AStaticMeshActor>());
	const FString Purr = FPurrBuild::LevelText(Level, { TEXT("physics") }).Purr;
	TestTrue(FString::Printf(TEXT("the match has their bodies: %s"), *Purr.Left(3000)), Purr.Contains(TEXT("mass = 40")) && Purr.Contains(TEXT("mass = 90")) && Purr.Contains(TEXT("mass = 7")) && Purr.Contains(TEXT("maxAngularVelocity = 1.570796")));

	TestTrue(TEXT("one Undo"), GEditor->UndoTransaction());
	TestTrue(TEXT("brings back Unreal's own"), Named(Level, TEXT("One")) && Named(Level, TEXT("One"))->IsA<AStaticMeshActor>() && Falls(Level, TEXT("One")) && Falls(Level, TEXT("Counts")) && !BodyOf(Level, TEXT("Counts")));
	return true;
}
