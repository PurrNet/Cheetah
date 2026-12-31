#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

class AStaticMeshActor;
class UBlueprint;
class UPhysicalMaterial;
class UStaticMesh;

/**
 * What a case is written with (cases/unreal/<game>/<Game>Cases.cpp): the scenes of a game, each with what's in it and what is
 * watched of it, made alike in the engine's project and in the match's.
 *
 *   CASES(bodies)
 *   {
 *       Scene(TEXT("falls/ball"), 2, TEXT("A ball of 1 kg falls 3 m onto a floor."), [] {
 *           Floor();
 *           Watch(TEXT("ball"), Put<ABall>(V(0, 0, 300)), TEXT("place turn"));
 *       });
 *   }
 *
 * The scenes of a game are in one level, each in a cell of its own far from the next: a place given or watched is from the
 * middle of the scene's cell. One that asks something of the whole level is a LevelOfItsOwn.
 */
namespace Against
{
	/** How far a cell is from the next, in centimeters. */
	constexpr double Cell = 10000;

	/** A value of the trace: what of which object, read after each tick. */
	struct FWatched
	{
		FString Value, Kind, Of;
		TWeakObjectPtr<UObject> Object;
		TWeakObjectPtr<UClass> Made; // Whose first in the cell it is, where the object comes to be as the scene goes
		int32 Which = 0;
		bool bWhere = false; // A place of the level's: from the cell's middle
		TArray<FString> After; // What it was after each tick, as JSON
	};

	struct FAllowed
	{
		double Within = 0;
		int32 Ticks = 1;
	};

	struct FScenario
	{
		FString Game, Name, Says;
		double Seconds = 1;
		bool bAlone = false;
		float TopSpin = 3600; // The project's Max Angular Velocity, in degrees a second
		TFunction<void()> Make;
		FVector Middle = FVector::ZeroVector; // Of its cell

		// As it was made last
		int32 From = 1;
		TArray<FWatched> Watched;
		TMap<FString, FAllowed> Allowed;
		TArray<TWeakObjectPtr<AActor>> Actors;
		TArray<FString> Uses;

		int32 Ticks() const { return FMath::RoundToInt(Seconds * 60); }
		void Read();
	};

	/** A text as JSON has one. */
	FString Quoted(const FString& Text);
	/** Every scene of every game, as the cases say them. */
	TArray<FScenario>& All();
	/** Makes a scene in its cell of a level. */
	void MakeIn(FScenario& One, UWorld* World);

	struct FCases
	{
		FCases(const TCHAR* Game, void (*Say)());
	};
#define CASES(Game) \
	static void Cases_##Game(); \
	static const Against::FCases Says_##Game(TEXT(#Game), &Cases_##Game); \
	static void Cases_##Game()

	// ---- What a game's cases say ----

	void Scene(const FString& Name, double Seconds, const FString& Says, TFunction<void()> Make);
	/** ...in a level with no other. It costs a build of its own. */
	void LevelOfItsOwn(const FString& Name, double Seconds, const FString& Says, TFunction<void()> Make);
	/** The project's Max Angular Velocity for all scenes of the game, in degrees a second: said before the first. Unreal's own is 3600. */
	void ProjectTopSpin(float Degrees);

	// ---- What a scene says as it's made ----

	inline FVector V(double X, double Y, double Z) { return FVector(X, Y, Z); }
	UWorld* World();
	/** Where the scene's cell is in the level, for what takes a place of the level's. */
	FVector Middle();

	/** An Actor there, set before anything of it runs. */
	AActor* PutOf(UClass* Class, const FTransform& At, TFunctionRef<void(AActor*)> Set = [](AActor*) {});
	template <typename T>
	T* Put(const FVector& At, const FRotator& Turn = FRotator::ZeroRotator, const FVector& Size = FVector::OneVector)
	{
		return CastChecked<T>(PutOf(T::StaticClass(), FTransform(Turn, At, Size)));
	}
	template <typename T, typename F> requires std::is_invocable_v<F, T&>
	T* Put(const FVector& At, F&& Set)
	{
		return CastChecked<T>(PutOf(T::StaticClass(), FTransform(At), [&Set](AActor* One) { Set(*CastChecked<T>(One)); }));
	}

	/** Scenery, a Static Mesh Actor of one of Unreal's own shapes (Cube, Sphere, Cylinder, Cone) of a size in centimeters. */
	AStaticMeshActor* Block(const TCHAR* Shape, const FVector& At, const FVector& Size, const FRotator& Turn = FRotator::ZeroRotator, UPhysicalMaterial* Of = nullptr);
	/** ...of a mesh. */
	AStaticMeshActor* Block(UStaticMesh* Mesh, const FVector& At, const FVector& Scale = FVector::OneVector, const FRotator& Turn = FRotator::ZeroRotator);
	/** A floor whose top is at 0, 20 m across. */
	AStaticMeshActor* Floor(UPhysicalMaterial* Of = nullptr, double Across = 2000);
	/** An Actor of Unreal's own with nothing but a place, as an empty one of the level's that holds others. */
	AActor* Empty(const FVector& At, const FRotator& Turn = FRotator::ZeroRotator, const FVector& Size = FVector::OneVector);
	/** Attaches one Actor to another as the editor does, where it is. */
	void Hang(AActor* Child, AActor* Parent);
	/** By: which way it goes with another's, where it says (Average, Min, Multiply, Max). Power: its Raise Mass To Power, as Unreal has it. */
	UPhysicalMaterial* Material(float Friction, float Bounce, int32 FrictionBy = -1, int32 BounceBy = -1, float Density = 1, float Power = 0.75f);
	/** A mesh of these triangles, which is its own collision (Use Complex Collision As Simple), or with none but its hull. */
	UStaticMesh* Mesh(const FString& Name, const TArray<FVector>& Corners, const TArray<int32>& Triangles, bool bComplex);

	/**
	 * What of an object the trace has: place, turn, size, there, a component's or an Actor's, or UPROPERTYs by their names. One
	 * with a * after its name is a place of the level's.
	 */
	void Watch(const FString& Name, UObject* Object, const FString& Of);
	/** ...of an Actor of a class that isn't there yet. Which: of those there are, by how they were made. */
	void WatchMade(const FString& Name, UClass* Class, const FString& Of, int32 Which = 0);
	/** How many of a class there are. */
	void WatchCount(const FString& Name, UClass* Class);

	/** How far apart two values of a kind may be, and how many ticks sooner or later one may have it. */
	void Allow(const FString& Kind, double Within, int32 Ticks = 1);
	/** The solvers differ in how a body comes to rest on another. */
	void Soft();
	/** The first tick that's compared. */
	void From(int32 Tick);
	/** A header of the case's that no Actor of the level has in it. */
	void Uses(const FString& Header);
	/** A Blueprint of the case's is done: one that Unreal can't compile says nothing. */
	void Drawn(const UBlueprint* Is);
	/** What's made next can't say something that the case needs. */
	void Fail(const FString& Why);
}
