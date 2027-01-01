// What Unreal's Details have for what the match plays: each setting changed by itself has to change the match or be said

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Landscape.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeLayerInfoObject.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintActor.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PurrAnimDrawing.h"
#include "PurrBody.h"
#include "PurrCharacterMovement.h"
#include "PurrIgnored.h"
#include "PurrProbe.h"
#include "PurrTestCheck.h"
#include "PurrWheel.h"
#include "Simulated.h"
#include "runs/Counter.h"

namespace
{
	// What does nothing in the match and isn't said, each with why it needn't be
	const TCHAR* const Harmless[] = {
		// The editor's own, or a machine's alone
		TEXT("Actor.PivotOffset"), TEXT("Actor.bCanBeInCluster"), TEXT("Actor.bFindCameraComponentWhenViewTarget"), TEXT("Actor.bMigratingAsset"), TEXT("Actor.bRelevantForLevelBounds"),
		TEXT("Actor.bIgnoresOriginShifting"), TEXT("Actor.bGenerateOverlapEventsDuringLevelStreaming"), TEXT("Actor.UpdateOverlapsMethodDuringLevelStreaming"), TEXT("Actor.bCanBeDamaged"),
		TEXT("PrimitiveComponent.bConsiderForActorPlacementWhenHidden"), TEXT("PrimitiveComponent.bReplicatePhysicsToAutonomousProxy"), TEXT("StaticMeshComponent.bEnable*MeshPainting"),
		TEXT("StaticMeshComponent.OverriddenMeshPaint*"), TEXT("ShapeComponent.LineThickness"), TEXT("ShapeComponent.ShapeColor"),
		// Unreal's own ticks, of what isn't the match's
		TEXT("Actor.PrimaryActorTick*"), TEXT("Actor.bAllowTickBeforeBeginPlay"), TEXT("Actor.bAsyncPhysicsTickEnabled"),
		// A mesh's looks, and what it's built with. Its own collision is its Body Setup's
		TEXT("StaticMesh.NaniteSettings.*"), TEXT("StaticMesh.LightMap*"), TEXT("StaticMesh.MeshPaint*"), TEXT("StaticMesh.StaticMeshPaintSupport"), TEXT("StaticMesh.DistanceField*"), TEXT("StaticMesh.bGenerateMeshDistanceField"),
		TEXT("StaticMesh.*BoundsExtension"), TEXT("StaticMesh.NeverStream"), TEXT("StreamableRenderAsset.*"), TEXT("StaticMesh.bAllowCPUAccess"), TEXT("StaticMesh.bSupport*"), TEXT("StaticMesh.bUseLegacyTangentScaling"),
		TEXT("StaticMesh.bCustomizedCollision"), TEXT("StaticMesh.bHasNavigationData"),
		// Events and numbers that only code asks Unreal's own physics for
		TEXT("PrimitiveComponent.BodyInstance.bNotifyRigidBodyCollision"), TEXT("PrimitiveComponent.BodyInstance.bGenerateWakeEvents"), TEXT("PrimitiveComponent.bReturnMaterialOnMove"), TEXT("PrimitiveComponent.bMultiBodyOverlap"),
		TEXT("PrimitiveComponent.bApplyImpulseOnDamage"), TEXT("SceneComponent.bShouldUpdatePhysicsVolume"), TEXT("PrimitiveComponent.bAlwaysCreatePhysicsState"),
		// How Unreal does what the match does by itself
		TEXT("PrimitiveComponent.BodyInstance.bUpdateKinematicFromSimulation"), TEXT("PrimitiveComponent.BodyInstance.bUpdateMassWhenScaleChanges"),
		// Nothing by itself: what it names is set, and that counts
		TEXT("PrimitiveComponent.BodyInstance.CollisionProfileName"), TEXT("PhysicalMaterial.bOverride*CombineMode"), TEXT("StaticMeshComponent.bUseDefaultCollision"),
		// ...and nothing unless one beside it is on, which is said then, or is in a mode that it's for
		TEXT("PrimitiveComponent.BodyInstance.SolverAsyncDeltaTime"), TEXT("PrimitiveComponent.BodyInstance.CustomDOFPlaneNormal"), TEXT("PrimitiveComponent.BodyInstance.bLockTranslation"), TEXT("PrimitiveComponent.BodyInstance.bLockRotation"),
		TEXT("PhysicsConstraintComponent.ConstraintInstance.ProfileInstance.LinearPlasticity*"),
		// An angular limit's spring is on as it's made, at a stiffness that nothing gives way by
		TEXT("PhysicsConstraintComponent.ConstraintInstance.ProfileInstance.ConeLimit.bSoftConstraint=False"), TEXT("PhysicsConstraintComponent.ConstraintInstance.ProfileInstance.TwistLimit.bSoftConstraint=False"),
		TEXT("PhysicsConstraintComponent.ConstraintInstance.ProfileInstance.ConeLimit.Damping"), TEXT("PhysicsConstraintComponent.ConstraintInstance.ProfileInstance.TwistLimit.Damping"),
		// How an asset keeps a Custom preset's answers, which are what counts. The collisions of tests/engine_against_match play those
		TEXT("PrimitiveComponent.BodyInstance.CollisionResponses"), TEXT("PrimitiveComponent.BodyInstance.CollisionResponses.ResponseArray.*"),
		// Unreal's own say, as it gives the plugin the triangles of a mesh, and this one has one LOD
		TEXT("StaticMesh.LODForCollision"), TEXT("StaticMesh.AssetImportData"),
		// The test's own
		TEXT("Counter.*"),
		// A mesh's own body, which a component has its own in place of
		TEXT("BodySetup.DefaultInstance.*"), TEXT("BodySetupCore.PhysicsType"), TEXT("BodySetup.PhysicsType"), TEXT("BodySetup.bConsiderForBounds"), TEXT("BodySetup.bNeverNeedsCookedCollisionData"), TEXT("BodySetupCore.CollisionReponse"),
		// The names of a mesh's shapes. Chaos doesn't read a Rest Offset
		TEXT("BodySetup.AggGeom.*.Name"), TEXT("BodySetup.AggGeom.*.bIsGenerated"), TEXT("BodySetup.AggGeom.*.RestOffset"),
		// What breaks, hurts or is painted by it is the game's to say
		TEXT("PhysicalMaterial.Strength.*"), TEXT("PhysicalMaterial.DamageModifier.*"), TEXT("PhysicalMaterial.DebugColor"), TEXT("PhysicalMaterial.SurfaceType"),
		// Where a constraint's frames are is worked out from where it stands, and an Actor of the match is one body
		TEXT("PhysicsConstraintComponent.ConstraintInstance.Pos?"), TEXT("PhysicsConstraintComponent.ConstraintInstance.PriAxis?"), TEXT("PhysicsConstraintComponent.ConstraintInstance.SecAxis?"),
		TEXT("PhysicsConstraintComponent.ConstraintInstance.ConstraintBone?"), TEXT("PhysicsConstraintComponent.ComponentName?.ComponentName"),
		// The match's own way: a trace meets a mesh's simple collision where it has one
		TEXT("BodySetup.CollisionTraceFlag=CTF_UseSimpleAndComplex"), TEXT("BodySetup.CollisionTraceFlag=CTF_UseSimpleAsComplex"),
		// With the project's own planes, which this one has none of
		TEXT("PurrBodyComponent.Plane=None"),
		// A Landscape's looks, and what it's built with
		TEXT("Landscape.bGrassEnabled"), TEXT("LandscapeProxy.*Nanite*"), TEXT("LandscapeProxy.StreamingDistanceMultiplier"), TEXT("LandscapeProxy.LandscapeMaterial"), TEXT("LandscapeProxy.LandscapeHoleMaterial"),
		TEXT("LandscapeProxy.*BoundsExtension"), TEXT("LandscapeProxy.LightmassSettings.*"), TEXT("LandscapeProxy.GrassTypesOverrides"), TEXT("LandscapeProxy.bUseDynamicMaterialInstance"), TEXT("LandscapeProxy.MaxPaintedLayersPerComponent"),
		TEXT("LandscapeProxy.bStrip*WhenCooked*"), TEXT("LandscapeLayerInfoObject.Hardness"), TEXT("LandscapeLayerInfoObject.SplineFalloff*"), TEXT("LandscapeLayerInfoObject.LayerUsageDebugColor"), TEXT("LandscapeLayerInfoObject.Blend*"),
		// ...which layer is the ground's, where its material is said to do nothing
		TEXT("LandscapeLayerInfoObject.MinimumCollisionRelevanceWeight"),
		// ...what Unreal's own collision is made with, which is the match's ground
		TEXT("LandscapeProxy.bBakeMaterialPositionOffsetIntoCollision"),
		// ...and what Unreal's own ground doesn't read of its body either
		TEXT("LandscapeProxy.BodyInstance.bUseCCD"), TEXT("LandscapeProxy.BodyInstance.bUseMACD"), TEXT("LandscapeProxy.BodyInstance.bIgnoreAnalyticCollisions"), TEXT("LandscapeProxy.BodyInstance.bNotifyRigidBodyCollision"),
		TEXT("LandscapeProxy.BodyInstance.bSmoothEdgeCollisions"), TEXT("LandscapeProxy.BodyInstance.PhysMaterialOverride"), TEXT("LandscapeProxy.bGenerateOverlapEvents"),
		TEXT("LandscapeProxy.BodyInstance.CollisionProfileName"), TEXT("LandscapeProxy.BodyInstance.CollisionResponses*"),
		// How instances look, and what no transform of theirs has
		TEXT("InstancedStaticMeshComponent.Instance*Distance*"), TEXT("InstancedStaticMeshComponent.InstancingRandomSeed"), TEXT("InstancedStaticMeshComponent.NumCustomDataFloats"), TEXT("InstancedStaticMeshComponent.bUseGpuLodSelection"),
		TEXT("InstancedStaticMeshComponent.PerInstanceSMData.Transform.?Plane.W"),
		// For a mesh that an animation moves, which PurrAnimSettingsTest.cpp has
		TEXT("SkeletalBodySetup.bSkipScaleFromAnimation"),
		// For a Physical Animation Component, which a game's code adds
		TEXT("SkeletalBodySetup.CurrentPhysicalAnimationProfile.*"),
		// A wheel's trace asks what stops it, which overlapping doesn't. A project can name 18 channels of its own
		TEXT("PurrWheelComponent.WheelTraceCollisionResponses.*=ECR_Overlap"), TEXT("PurrWheelComponent.WheelTraceCollisionResponses.GameTraceChannel19"),
		TEXT("PurrWheelComponent.WheelTraceCollisionResponses.GameTraceChannel2?"), TEXT("PurrWheelComponent.WheelTraceCollisionResponses.GameTraceChannel3?"), TEXT("PurrWheelComponent.WheelTraceCollisionResponses.GameTraceChannel4?"), TEXT("PurrWheelComponent.WheelTraceCollisionResponses.GameTraceChannel50"),
		// The NavMesh's, which PurrNavigationTest.cpp holds to Unreal's own
		TEXT("ActorComponent.bCanEverAffectNavigation"), TEXT("LandscapeProxy.bUsedForNavigation"), TEXT("LandscapeProxy.bFillCollisionUnderLandscapeForNavmesh"), TEXT("LandscapeProxy.NavigationGeometryGatheringMode"), TEXT("PrimitiveComponent.bFillCollisionUnderneathForNavmesh"), TEXT("PrimitiveComponent.bRasterizeAsFilledConvexVolume"), TEXT("ShapeComponent.AreaClassOverride"),
		TEXT("ShapeComponent.bDynamicObstacle"), TEXT("ShapeComponent.bUseSystemDefaultObstacleAreaClass"),
	};

	template <typename T>
	T* Put(AActor* On, const TCHAR* Profile = nullptr, USceneComponent* Under = nullptr)
	{
		T* Is = NewObject<T>(On);
		if constexpr (TIsDerivedFrom<T, USceneComponent>::Value)
		{
			USceneComponent* const Root = Under ? Under : On->GetRootComponent();
			Root ? (void)Is->SetupAttachment(Root) : (void)On->SetRootComponent(Is);
		}
		if constexpr (TIsDerivedFrom<T, UPrimitiveComponent>::Value)
		{
			if (Profile) Is->SetCollisionProfileName(Profile);
		}
		On->AddInstanceComponent(Is);
		Is->RegisterComponent();
		return Is;
	}

	// The project's own, as what an asset of Unreal's has isn't anyone's to set
	UPackage* Package(const TCHAR* Name)
	{
		return CreatePackage(*(FString(TEXT("/Temp/")) + Name));
	}

	UStaticMesh* Cube(ECollisionTraceFlag How)
	{
		const FString Name = FString::Printf(TEXT("SettingsCube%d"), int32(How));
		UStaticMesh* Is = DuplicateObject(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), Package(*Name), *Name);
		Is->SetFlags(RF_Public | RF_Standalone);
		UBodySetup* Setup = Is->GetBodySetup();
		Setup->CollisionTraceFlag = How;
		Setup->AggGeom.BoxElems.SetNum(1);
		Setup->AggGeom.BoxElems[0].X = Setup->AggGeom.BoxElems[0].Y = Setup->AggGeom.BoxElems[0].Z = 100;
		Setup->AggGeom.SphereElems.Add(FKSphereElem(30));
		Setup->AggGeom.SphylElems.Add(FKSphylElem(20, 40));
		return Is;
	}
}

void CheckSettings(UWorld* World)
{
	FPurrProbe Probe(World, { TEXT("physics"), TEXT("touches"), TEXT("kinds"), TEXT("hears\tACounter") }, Harmless);
	UPhysicalMaterial* Slick = NewObject<UPhysicalMaterial>(Package(TEXT("SettingsSlick")), TEXT("SettingsSlick"), RF_Public | RF_Standalone);
	Slick->Friction = 0.123f;
	Probe.Another = { { UPhysicalMaterial::StaticClass(), Slick }, { UStaticMesh::StaticClass(), LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")) }, { AActor::StaticClass(), nullptr } };
	TArray<AActor*> Made;
	const auto Actor = [&](const TCHAR* Setup, UClass* Class = ACounter::StaticClass())
	{
		for (AActor* One : Made) One->Destroy();
		Made.Reset();
		Probe.Setup = Setup;
		AActor* Is = World->SpawnActor<AActor>(Class);
		Is->SetActorLabel(TEXT("Probed"));
		return Made.Add_GetRef(Is);
	};
	const auto Another = [&](const FVector& At)
	{
		AActor* Is = World->SpawnActor<AActor>(ACounter::StaticClass());
		Put<UBoxComponent>(Is, TEXT("PhysicsActor"));
		Put<UPurrBodyComponent>(Is);
		Is->SetActorLocation(At);
		return Made.Add_GetRef(Is);
	};
	const auto Walker = [&]
	{
		AActor* Is = World->SpawnActor<AActor>(ACounter::StaticClass());
		Put<UCapsuleComponent>(Is, TEXT("Pawn"));
		Put<UPurrCharacterMovement>(Is);
		Is->SetActorLocation(FVector(0, 0, 900));
		return Made.Add_GetRef(Is);
	};
	{
		AActor* Crate = Actor(TEXT("body"));
		UBoxComponent* Box = Put<UBoxComponent>(Crate, TEXT("PhysicsActor"));
		UPurrBodyComponent* Body = Put<UPurrBodyComponent>(Crate);
		Probe.Each(Box);
		Probe.Each(Body);
		Probe.Each(Crate);
		const FString Had = Probe.Told();
		Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		Check(Probe.Told() != Had, TEXT("what a component answers a channel counts"));
	}
	{
		AActor* Crate = Actor(TEXT("a part"));
		UBoxComponent* Box = Put<UBoxComponent>(Crate, TEXT("PhysicsActor"));
		Put<UPurrBodyComponent>(Crate);
		Probe.Each(Put<USphereComponent>(Crate, TEXT("PhysicsActor"), Box));
	}
	{
		AActor* Crate = Actor(TEXT("a material"));
		USphereComponent* Ball = Put<USphereComponent>(Crate, TEXT("PhysicsActor"));
		Put<UPurrBodyComponent>(Crate);
		UPhysicalMaterial* Ice = NewObject<UPhysicalMaterial>(Package(TEXT("SettingsMaterial")), TEXT("SettingsMaterial"), RF_Public | RF_Standalone);
		Ball->SetPhysMaterialOverride(Ice);
		Probe.Each(Ice);
	}
	{
		UBoxComponent* Box = Put<UBoxComponent>(Actor(TEXT("a trigger")), TEXT("OverlapAllDynamic"));
		Probe.Each(Box);
	}
	{
		UBoxComponent* Box = Put<UBoxComponent>(Actor(TEXT("a wall of the match")), TEXT("BlockAllDynamic"));
		Walker();
		Probe.Each(Box);
	}
	for (const int32 Which : { 0, 1, 2 }) // On a body, scenery, and scenery's triangles
	{
		const bool bScenery = Which > 0;
		AActor* Crate = Actor(Which == 0 ? TEXT("a mesh") : Which == 1 ? TEXT("scenery") : TEXT("triangles"), bScenery ? AStaticMeshActor::StaticClass() : ACounter::StaticClass());
		UStaticMesh* Model = Cube(Which == 2 ? CTF_UseComplexAsSimple : CTF_UseDefault);
		UStaticMeshComponent* Mesh = bScenery ? CastChecked<AStaticMeshActor>(Crate)->GetStaticMeshComponent() : Put<UStaticMeshComponent>(Crate, TEXT("PhysicsActor"));
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Model);
		if (!bScenery) Put<UPurrBodyComponent>(Crate);
		Another(FVector(0, 0, 400));
		Walker();
		Probe.Each(Mesh);
		Probe.Each(Model);
		Probe.Each(Model->GetBodySetup());
	}
	for (const TCHAR* Kind : { TEXT("a hinge"), TEXT("a weld"), TEXT("a ball"), TEXT("a slider along X"), TEXT("a hinge's motor"), TEXT("a ball's motor"), TEXT("a ball's two motors"), TEXT("a slider along X with a motor"), TEXT("a slider along Y with a motor"), TEXT("a slider along Z with a motor") })
	{
		APhysicsConstraintActor* Joint = CastChecked<APhysicsConstraintActor>(Actor(Kind, APhysicsConstraintActor::StaticClass()));
		UPhysicsConstraintComponent* Its = Joint->GetConstraintComp();
		Its->ConstraintActor1 = Another(FVector(0, 0, 100));
		Its->ConstraintActor2 = Another(FVector(0, 0, 400));
		Joint->SetActorScale3D(FVector(2));
		FConstraintInstance& Is = Its->ConstraintInstance;
		const FString Name = Kind;
		const bool bHinge = Name.StartsWith(TEXT("a hinge")), bBall = Name.StartsWith(TEXT("a ball")), bSlider = Name.StartsWith(TEXT("a slider"));
		Is.SetAngularTwistLimit(bHinge || bBall ? ACM_Limited : ACM_Locked, 45);
		Is.SetAngularSwing1Limit(bBall ? ACM_Limited : ACM_Locked, 45);
		Is.SetAngularSwing2Limit(bBall ? ACM_Limited : ACM_Locked, 45);
		const int32 Along = Name.Contains(TEXT("along Y")) ? 1 : Name.Contains(TEXT("along Z")) ? 2 : 0;
		Is.SetLinearLimits(bSlider && Along == 0 ? LCM_Limited : LCM_Locked, bSlider && Along == 1 ? LCM_Limited : LCM_Locked, bSlider && Along == 2 ? LCM_Limited : LCM_Locked, 100);
		if (Name.Contains(TEXT("motor")))
		{
			FLinearDriveConstraint& Goes = Is.ProfileInstance.LinearDrive;
			const bool bTwo = Name.EndsWith(TEXT("motors"));
			FAngularDriveConstraint& About = Is.ProfileInstance.AngularDrive;
			for (FConstraintDrive* One : { &Goes.XDrive, &Goes.YDrive, &Goes.ZDrive, &About.TwistDrive, &About.SwingDrive, &About.SlerpDrive })
			{
				One->Stiffness = 50;
				One->Damping = 5;
			}
			About.AngularDriveMode = bBall && !bTwo ? EAngularDriveMode::SLERP : EAngularDriveMode::TwistAndSwing;
			for (FConstraintDrive* One : { bSlider ? (Along == 1 ? &Goes.YDrive : Along == 2 ? &Goes.ZDrive : &Goes.XDrive) : bBall && !bTwo ? &About.SlerpDrive : &About.TwistDrive, bTwo ? &About.SwingDrive : &About.TwistDrive })
			{
				One->bEnablePositionDrive = One->bEnableVelocityDrive = true;
			}
		}
		Probe.Each(Its);
	}
	{
		AActor* Enemy = Actor(TEXT("hit bones"));
		USkeletalMeshComponent* Skin = Put<USkeletalMeshComponent>(Enemy, TEXT("PhysicsActor"));
		UPhysicsAsset* Bones = DuplicateObject<UPhysicsAsset>(Body()->GetPhysicsAsset(), Package(TEXT("SettingsBones")), TEXT("SettingsBones"));
		Bones->SetFlags(RF_Public | RF_Standalone);
		Skin->SetSkeletalMeshAsset(Body());
		Skin->SetPhysicsAsset(Bones);
		Another(FVector(0, 0, 400));
		Walker();
		Probe.But = USkinnedMeshComponent::StaticClass(); // (PurrAnimSettingsTest.cpp has those)
		Probe.Each(Skin);
		Probe.But = nullptr;
		Probe.Each(Bones->SkeletalBodySetups[0]);
	}
	{
		UInstancedStaticMeshComponent* Many = Put<UInstancedStaticMeshComponent>(Actor(TEXT("instances"), AActor::StaticClass()), TEXT("BlockAll"));
		Many->SetStaticMesh(Cube(CTF_UseDefault));
		Many->AddInstance(FTransform(FVector(0, 300, 0)));
		Many->AddInstance(FTransform(FVector(0, 900, 0)));
		Another(FVector(0, 0, 400));
		Walker();
		Probe.Each(Many);
	}
	{
		ALandscape* Land = CastChecked<ALandscape>(Actor(TEXT("a Landscape"), ALandscape::StaticClass()));
		constexpr int32 Side = 8;
		TArray<uint16> Heights;
		for (int32 i = 0; i < Side * Side; i++) Heights.Add(32768 + 64 * (i % 5));
		ULandscapeLayerInfoObject* Mud = NewObject<ULandscapeLayerInfoObject>(Package(TEXT("SettingsMud")), TEXT("SettingsMud"), RF_Public | RF_Standalone);
		*FindFProperty<FNameProperty>(ULandscapeLayerInfoObject::StaticClass(), TEXT("LayerName"))->ContainerPtrToValuePtr<FName>(Mud) = TEXT("Mud");
		FLandscapeImportLayerInfo Painted(TEXT("Mud"));
		Painted.LayerInfo = Mud;
		Painted.LayerData.Init(255, Side * Side);
		TMap<FGuid, TArray<uint16>> HeightsOf;
		HeightsOf.Add(FGuid(), Heights);
		TMap<FGuid, TArray<FLandscapeImportLayerInfo>> LayersOf;
		LayersOf.Add(FGuid(), { Painted });
		Land->Import(FGuid::NewGuid(), 0, 0, Side - 1, Side - 1, 1, Side - 1, HeightsOf, nullptr, LayersOf, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
		Another(FVector(0, 0, 400));
		Walker();
		TInlineComponentArray<ULandscapeHeightfieldCollisionComponent*> Grounds(Land);
		Check(Grounds.Num() == 1 && Grounds[0]->ComponentLayerInfos.Contains(Mud), TEXT("the Landscape is painted with a layer"));
		Probe.Each(Mud);
		Probe.Each(Land);
	}
	{
		AActor* Car = Actor(TEXT("a wheel"));
		Put<UBoxComponent>(Car, TEXT("PhysicsActor"));
		Put<UPurrBodyComponent>(Car);
		Probe.Each(Put<UPurrWheelComponent>(Car));
	}
	{
		// A trigger that hears nothing, and hit bones that none hears, are only worth a word where code of the match listens
		AActor* Zone = Actor(TEXT("a trigger that listens"));
		Zone->SetActorLabel(TEXT("Zone"));
		UBoxComponent* Box = Put<UBoxComponent>(Zone, TEXT("OverlapAllDynamic"));
		AActor* Enemy = Made.Add_GetRef(World->SpawnActor<AActor>(ACounter::StaticClass()));
		Enemy->SetActorLabel(TEXT("Enemy"));
		USkeletalMeshComponent* Skin = Put<USkeletalMeshComponent>(Enemy, TEXT("CharacterMesh"));
		Skin->SetSkeletalMeshAsset(Body());
		Check(!Skin->GetGenerateOverlapEvents() && Skin->GetPhysicsAsset(), TEXT("Unreal's own character has hit bones and doesn't generate overlap events as it's made"));
		const auto Says = [&](const FString& Deaf, const FString& Unheard, const TCHAR* What)
		{
			const FString Said = Probe.Said();
			const FString Want = (Deaf.IsEmpty() ? FString() : FString::Printf(TEXT("Zone's %s has Generate Overlap Events off, so it hears nothing. Turn it on.\n"), *Deaf))
				+ (Unheard.IsEmpty() ? FString() : FString::Printf(TEXT("Enemy's %s has Generate Overlap Events off, so no trigger hears its hit bones. Turn it on.\n"), *Unheard));
			Check(Said == Want, *FString::Printf(TEXT("%s: %s"), What, *Said.Replace(TEXT("\n"), TEXT(" | "))));
		};
		Says({}, Skin->GetName(), TEXT("hit bones that a trigger with code would hear are warned of"));
		Skin->SetGenerateOverlapEvents(true);
		Says({}, {}, TEXT("...and with Generate Overlap Events on they aren't"));
		Box->SetGenerateOverlapEvents(false);
		Says(Box->GetName(), {}, TEXT("a trigger whose code listens and that hears nothing is warned of"));
		Box->SetGenerateOverlapEvents(true);
		Skin->SetGenerateOverlapEvents(false);
		Skin->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
		Says({}, {}, TEXT("hit bones that ignore the trigger aren't warned of"));
		Skin->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
		const TArray<FString> Had = Probe.Fields;
		Probe.Fields.Remove(TEXT("hears\tACounter"));
		Box->SetGenerateOverlapEvents(false);
		Says({}, {}, TEXT("where no code of the match listens, neither is said"));
		Probe.Fields = Had;
	}
	{
		// What a class has that only those the match makes go by
		Actor(TEXT("a class"));
		Probe.Fields.Add(TEXT("class\tACounter\tASimulatedActor ACounter"));
		Probe.Each(ACounter::StaticClass()->GetDefaultObject());
	}
	for (AActor* One : Made) One->Destroy();
	Probe.Judge(FPurrIgnored::All(), 200);
}
