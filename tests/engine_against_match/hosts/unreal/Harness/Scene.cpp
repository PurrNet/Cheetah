#include "Scene.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "MeshDescription.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "UObject/EnumProperty.h"
#include "UObject/TextProperty.h"

namespace Against
{
	namespace
	{
		TArray<TPair<const TCHAR*, void (*)()>>& Games()
		{
			static TArray<TPair<const TCHAR*, void (*)()>> Out;
			return Out;
		}
		const TCHAR* Saying = nullptr;
		float SayingTopSpin = 0;
		FScenario* Now = nullptr;
		UWorld* In = nullptr;

		FScenario& Its()
		{
			checkf(Now, TEXT("say it in a Scene's own function, which makes it"));
			return *Now;
		}

		/** What PurrDrawing.h says of a node that isn't as it was drawn, which it goes on after. */
		struct FHearsDrawing : FOutputDevice
		{
			FString Said;
			FHearsDrawing() { GLog->AddOutputDevice(this); }
			virtual ~FHearsDrawing() override { GLog->RemoveOutputDevice(this); }
			virtual void Serialize(const TCHAR* Line, ELogVerbosity::Type, const FName&) override
			{
				if (FCString::Strstr(Line, TEXT("PURR_TEST FAIL"))) Said += FString(TEXT("\n")) + Line;
			}
		};

		const TCHAR* Nowhere(const FString& Kind) // What's gone, or isn't there yet
		{
			return Kind == TEXT("place") || Kind == TEXT("size") ? TEXT("[99999,99999,99999]") : Kind == TEXT("turn") ? TEXT("[0,0,0,1]") : Kind == TEXT("number") ? TEXT("99999") : Kind == TEXT("count") ? TEXT("-1") : Kind == TEXT("flag") ? TEXT("false") : TEXT("\"gone\"");
		}
		FString Text(double Number) { return FMath::IsFinite(Number) ? FString::Printf(TEXT("%.6f"), Number) : FString(TEXT("null")); }
		FString Text(const FVector& At) { return FString::Printf(TEXT("[%s,%s,%s]"), *Text(At.X), *Text(At.Y), *Text(At.Z)); }
		FString Text(const FQuat& Turn) { return FString::Printf(TEXT("[%s,%s,%s,%s]"), *Text(Turn.X), *Text(Turn.Y), *Text(Turn.Z), *Text(Turn.W)); }

		// Which kind of the judge's a value is. Empty for one a trace can't have
		FString KindOf(const FProperty* Of, bool bWhere)
		{
			if (bWhere) return TEXT("place");
			if (Of->IsA<FBoolProperty>()) return TEXT("flag");
			if (Of->IsA<FEnumProperty>()) return TEXT("count");
			if (const FNumericProperty* Number = CastField<FNumericProperty>(Of)) return Number->IsInteger() ? TEXT("count") : TEXT("number");
			if (Of->IsA<FStrProperty>() || Of->IsA<FNameProperty>() || Of->IsA<FObjectPropertyBase>()) return TEXT("word");
			if (const FStructProperty* Struct = CastField<FStructProperty>(Of))
			{
				if (Struct->Struct == TBaseStructure<FVector>::Get()) return TEXT("number");
				if (Struct->Struct == TBaseStructure<FRotator>::Get() || Struct->Struct == TBaseStructure<FQuat>::Get()) return TEXT("turn");
			}
			return FString();
		}

		FString ValueOf(const UObject* Object, const FProperty* Of, bool bWhere, const FVector& Middle)
		{
			const void* At = Of->ContainerPtrToValuePtr<void>(Object);
			if (const FBoolProperty* Bool = CastField<FBoolProperty>(Of)) return Bool->GetPropertyValue(At) ? TEXT("true") : TEXT("false");
			if (const FEnumProperty* Enum = CastField<FEnumProperty>(Of)) return LexToString(Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(At));
			if (const FNumericProperty* Number = CastField<FNumericProperty>(Of)) return Number->IsInteger() ? LexToString(Number->GetSignedIntPropertyValue(At)) : Text(Number->GetFloatingPointPropertyValue(At));
			if (const FStrProperty* String = CastField<FStrProperty>(Of)) return Quoted(String->GetPropertyValue(At));
			if (const FNameProperty* Name = CastField<FNameProperty>(Of)) return Quoted(Name->GetPropertyValue(At).ToString());
			if (const FObjectPropertyBase* Pointer = CastField<FObjectPropertyBase>(Of))
			{
				const UObject* Is = Pointer->GetObjectPropertyValue(At);
				return Quoted(!IsValid(Is) ? FString(TEXT("none")) : Is->GetClass()->GetName());
			}
			const UScriptStruct* Struct = CastFieldChecked<FStructProperty>(Of)->Struct;
			if (Struct == TBaseStructure<FVector>::Get()) return Text(*static_cast<const FVector*>(At) - (bWhere ? Middle : FVector::ZeroVector));
			if (Struct == TBaseStructure<FRotator>::Get()) return Text(static_cast<const FRotator*>(At)->Quaternion());
			return Text(*static_cast<const FQuat*>(At));
		}

		bool Called(const FString& Of, const TCHAR* Word) { return Of.Equals(Word, ESearchCase::CaseSensitive); } // A UPROPERTY may be a Turn or a Size

		void Add(const FString& Name, UObject* Object, UClass* Class, const FString& Of, int32 Which)
		{
			TArray<FString> Words;
			Of.ParseIntoArrayWS(Words);
			for (FString& One : Words)
			{
				FWatched Is;
				Is.bWhere = One.RemoveFromEnd(TEXT("*"));
				Is.Of = One;
				Is.Value = Name + TEXT(" ") + One;
				Is.Object = Object;
				Is.Made = Object ? nullptr : Class;
				Is.Which = Which;
				if (Called(One, TEXT("place")) || Called(One, TEXT("turn")) || Called(One, TEXT("size"))) Is.Kind = One;
				else if (Called(One, TEXT("there"))) Is.Kind = TEXT("flag");
				else
				{
					const FProperty* Its = Class->FindPropertyByName(*One);
					Is.Kind = Its ? KindOf(Its, Is.bWhere) : FString();
					if (Is.Kind.IsEmpty()) Fail(FString::Printf(TEXT("%s has no UPROPERTY %s that a trace can have"), *Class->GetName(), *One));
				}
				Its().Watched.Add(MoveTemp(Is));
			}
		}

		const USceneComponent* PlaceOf(const UObject* Object)
		{
			const AActor* Actor = Cast<AActor>(Object);
			return Actor ? Actor->GetRootComponent() : Cast<USceneComponent>(Object);
		}

		bool IsGone(const UObject* Object)
		{
			const AActor* Actor = Cast<AActor>(Object);
			return !IsValid(Object) || (Actor && Actor->IsActorBeingDestroyed());
		}

		// Of a class, those in the scene's cell, by how they were made
		TArray<AActor*> AllOf(const UClass* Class, const FVector& Middle)
		{
			TArray<AActor*> Out;
			for (TActorIterator<AActor> One(In, const_cast<UClass*>(Class)); One; ++One)
			{
				const FVector From = One->GetActorLocation() - Middle;
				if (!One->IsActorBeingDestroyed() && FMath::Abs(From.X) < Cell / 2 && FMath::Abs(From.Y) < Cell / 2) Out.Add(*One);
			}
			return Out;
		}
	}

	FString Quoted(const FString& Text)
	{
		FString Out = TEXT("\"");
		for (const TCHAR One : Text)
		{
			if (One == '"' || One == '\\') Out.AppendChar('\\');
			if (One >= ' ') Out.AppendChar(One);
			else Out += FString::Printf(TEXT("\\u%04x"), int32(One));
		}
		return Out + TEXT("\"");
	}

	void FScenario::Read()
	{
		for (FWatched& One : Watched)
		{
			const UObject* Object = One.Object.Get();
			FString Is;
			if (One.Kind == TEXT("count") && One.Of.IsEmpty()) Is = LexToString(AllOf(One.Made.Get(), Middle).Num());
			else if (One.Made.IsValid())
			{
				const TArray<AActor*> Its = AllOf(One.Made.Get(), Middle);
				Object = Its.IsValidIndex(One.Which) ? Its[One.Which] : nullptr;
			}
			if (!Is.IsEmpty()) {}
			else if (Called(One.Of, TEXT("there"))) Is = IsGone(Object) ? TEXT("false") : TEXT("true");
			else if (IsGone(Object)) Is = Nowhere(One.Kind);
			else if (Called(One.Of, TEXT("place"))) Is = Text(PlaceOf(Object)->GetComponentLocation() - Middle);
			else if (Called(One.Of, TEXT("turn"))) Is = Text(PlaceOf(Object)->GetComponentQuat());
			else if (Called(One.Of, TEXT("size"))) Is = Text(PlaceOf(Object)->GetComponentScale());
			else Is = ValueOf(Object, Object->GetClass()->FindPropertyByName(*One.Of), One.bWhere, Middle);
			One.After.Add(MoveTemp(Is));
		}
	}

	TArray<FScenario>& All()
	{
		static TArray<FScenario> Out;
		static bool bSaid = false;
		if (!bSaid)
		{
			bSaid = true;
			Games().Sort([](const auto& A, const auto& B) { return FCString::Strcmp(A.Key, B.Key) < 0; });
			for (const auto& One : Games())
			{
				Saying = One.Key;
				SayingTopSpin = FScenario().TopSpin;
				One.Value();
			}
		}
		return Out;
	}

	FCases::FCases(const TCHAR* Game, void (*Say)())
	{
		Games().Emplace(Game, Say);
	}

	void Scene(const FString& Name, double Seconds, const FString& Says, TFunction<void()> Make)
	{
		FScenario& One = All().AddDefaulted_GetRef();
		One.Game = Saying;
		One.Name = One.Game + TEXT("/") + Name;
		One.Says = Says;
		One.Seconds = Seconds;
		One.TopSpin = SayingTopSpin;
		One.Make = MoveTemp(Make);
		// Round the level's middle, ring after ring: far from it a place is less exact. It's the scene's for good, with whom it is played as well
		int32 At = 0;
		for (const FScenario& Other : All()) At += &Other != &One && Other.Game == One.Game;
		int32 Ring = 0;
		while ((2 * Ring + 1) * (2 * Ring + 1) <= At) Ring++;
		if (Ring)
		{
			const int32 Along = At - (2 * Ring - 1) * (2 * Ring - 1), Side = Along / (2 * Ring), Step = Along % (2 * Ring) - Ring;
			One.Middle = (Side == 0 ? V(Step, -Ring, 0) : Side == 1 ? V(Ring, Step, 0) : Side == 2 ? V(-Step, Ring, 0) : V(-Ring, -Step, 0)) * Cell;
		}
	}

	void LevelOfItsOwn(const FString& Name, double Seconds, const FString& Says, TFunction<void()> Make)
	{
		Scene(Name, Seconds, Says, MoveTemp(Make));
		All().Last().bAlone = true;
		All().Last().Middle = FVector::ZeroVector;
	}

	void ProjectTopSpin(float Degrees) { SayingTopSpin = Degrees; }

	void MakeIn(FScenario& One, UWorld* Level)
	{
		TGuardValue<FScenario*> Making(Now, &One);
		In = Level;
		One.From = 1;
		One.Watched.Reset();
		One.Actors.Reset();
		One.Uses.Reset();
		One.Allowed = { { TEXT("place"), { 1, 1 } }, { TEXT("turn"), { 1, 1 } }, { TEXT("size"), { 0.01, 1 } }, { TEXT("number"), { 1, 1 } }, { TEXT("flag"), { 1, 1 } }, { TEXT("count"), { 1, 1 } }, { TEXT("word"), { 1, 1 } } };
		FHearsDrawing Hears;
		One.Make();
		GLog->Flush();
		if (!Hears.Said.IsEmpty()) Fail(Hears.Said);
	}

	UWorld* World() { return In; }
	FVector Middle() { return Its().Middle; }

	AActor* PutOf(UClass* Class, const FTransform& At, TFunctionRef<void(AActor*)> Set)
	{
		FTransform Place = At;
		Place.AddToTranslation(Its().Middle);
		AActor* Made = In->SpawnActorDeferred<AActor>(Class, Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		checkf(Made, TEXT("%s: no %s"), *Its().Name, *GetNameSafe(Class));
		Set(Made);
		Made->FinishSpawning(Place);
		Made->SetActorLabel(FString::Printf(TEXT("%s %s %d"), *Its().Name, *Class->GetName(), Its().Actors.Num()));
		Its().Actors.Add(Made);
		return Made;
	}

	AStaticMeshActor* Block(UStaticMesh* Is, const FVector& At, const FVector& Scale, const FRotator& Turn)
	{
		checkf(Is, TEXT("%s: no mesh"), *Its().Name);
		AStaticMeshActor* Made = CastChecked<AStaticMeshActor>(PutOf(AStaticMeshActor::StaticClass(), FTransform(Turn, At, Scale), [Is](AActor* One)
		{
			UStaticMeshComponent* Its = CastChecked<AStaticMeshActor>(One)->GetStaticMeshComponent();
			Its->SetMobility(EComponentMobility::Movable); // Until it has its mesh
			Its->SetStaticMesh(Is);
			Its->SetCollisionProfileName(TEXT("BlockAll"));
		}));
		Made->GetStaticMeshComponent()->SetMobility(EComponentMobility::Static);
		return Made;
	}

	AStaticMeshActor* Block(const TCHAR* Shape, const FVector& At, const FVector& Size, const FRotator& Turn, UPhysicalMaterial* Of)
	{
		AStaticMeshActor* Made = Block(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)), At, Size / 100, Turn);
		if (Of) Made->GetStaticMeshComponent()->SetPhysMaterialOverride(Of);
		return Made;
	}

	AStaticMeshActor* Floor(UPhysicalMaterial* Of, double Across)
	{
		return Block(TEXT("Cube"), V(0, 0, -50), V(Across, Across, 100), FRotator::ZeroRotator, Of);
	}

	AActor* Empty(const FVector& At, const FRotator& Turn, const FVector& Size)
	{
		return PutOf(AActor::StaticClass(), FTransform(Turn, At, Size), [&](AActor* One)
		{
			USceneComponent* Root = NewObject<USceneComponent>(One, TEXT("Root"));
			One->SetRootComponent(Root);
			One->AddInstanceComponent(Root);
			Root->RegisterComponent();
			Root->SetWorldTransform(FTransform(Turn, At + Its().Middle, Size));
		});
	}

	void Hang(AActor* Child, AActor* Parent)
	{
		Child->AttachToActor(Parent, FAttachmentTransformRules::KeepWorldTransform);
	}

	UPhysicalMaterial* Material(float Friction, float Bounce, int32 FrictionBy, int32 BounceBy, float Density, float Power)
	{
		UPhysicalMaterial* Made = NewObject<UPhysicalMaterial>(GetTransientPackage());
		Made->AddToRoot();
		Made->Friction = Friction;
		Made->Restitution = Bounce;
		Made->Density = Density;
		Made->RaiseMassToPower = Power;
		Made->bOverrideFrictionCombineMode = FrictionBy >= 0;
		Made->bOverrideRestitutionCombineMode = BounceBy >= 0;
		if (FrictionBy >= 0) Made->FrictionCombineMode = EFrictionCombineMode::Type(FrictionBy);
		if (BounceBy >= 0) Made->RestitutionCombineMode = EFrictionCombineMode::Type(BounceBy);
		return Made;
	}

	UStaticMesh* Mesh(const FString& Name, const TArray<FVector>& Corners, const TArray<int32>& Triangles, bool bComplex)
	{
		static TMap<FString, UStaticMesh*> Had;
		if (UStaticMesh** Is = Had.Find(Name)) return *Is;
		FMeshDescription Has;
		FStaticMeshAttributes(Has).Register();
		TArray<FVertexID> Points;
		for (const FVector& One : Corners)
		{
			Points.Add(Has.CreateVertex());
			Has.GetVertexPositions()[Points.Last()] = FVector3f(One);
		}
		const FPolygonGroupID Group = Has.CreatePolygonGroup();
		for (int32 i = 0; i + 2 < Triangles.Num(); i += 3)
		{
			TArray<FVertexInstanceID> Its;
			for (int32 k = 0; k < 3; k++) Its.Add(Has.CreateVertexInstance(Points[Triangles[i + k]]));
			Has.CreatePolygon(Group, Its);
		}
		UStaticMesh* Made = NewObject<UStaticMesh>(CreatePackage(*(TEXT("/Temp/Against/") + Name)), *Name, RF_Public | RF_Standalone);
		Made->AddToRoot();
		Made->GetStaticMaterials().Add(FStaticMaterial());
		UStaticMesh::FBuildMeshDescriptionsParams How;
		How.bBuildSimpleCollision = false;
		How.bAllowCpuAccess = true;
		How.bFastBuild = true;
		Made->BuildFromMeshDescriptions({ &Has }, How);
		Made->CreateBodySetup();
		UBodySetup* Shapes = Made->GetBodySetup();
		Shapes->CollisionTraceFlag = bComplex ? CTF_UseComplexAsSimple : CTF_UseSimpleAsComplex;
		if (!bComplex)
		{
			FKConvexElem Hull;
			Hull.VertexData = Corners;
			Hull.UpdateElemBox();
			Shapes->AggGeom.ConvexElems.Add(Hull);
		}
		Shapes->InvalidatePhysicsData();
		Shapes->CreatePhysicsMeshes();
		return Had.Add(Name, Made);
	}

	void Watch(const FString& Name, UObject* Object, const FString& Of)
	{
		checkf(Object, TEXT("%s watches nothing as %s"), *Its().Name, *Name);
		Add(Name, Object, Object->GetClass(), Of, 0);
	}

	void WatchMade(const FString& Name, UClass* Class, const FString& Of, int32 Which)
	{
		Add(Name, nullptr, Class, Of, Which);
	}

	void WatchCount(const FString& Name, UClass* Class)
	{
		FWatched Is;
		Is.Value = Name;
		Is.Kind = TEXT("count");
		Is.Made = Class;
		Its().Watched.Add(MoveTemp(Is));
	}

	void Allow(const FString& Kind, double Within, int32 Ticks) { Its().Allowed.Add(Kind, { Within, Ticks }); }
	void Soft()
	{
		Allow(TEXT("place"), 10, 3);
		Allow(TEXT("turn"), 5, 3);
	}
	void From(int32 Tick) { Its().From = Tick; }
	void Uses(const FString& Header) { Its().Uses.Add(Header); }
	void Drawn(const UBlueprint* Is) { if (Is->Status == BS_Error) Fail(Is->GetName() + TEXT(" doesn't compile in Unreal")); }
	void Fail(const FString& Why) { UE_LOG(LogTemp, Fatal, TEXT("[against] FAIL %s: %s"), Now ? *Now->Name : TEXT("a case"), *Why); }
}
