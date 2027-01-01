#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Changes each setting that Unreal's Details have for an object by itself, and hears what that comes to in the match. */
class FPurrProbe
{
public:
	/** Fields: of game.fields, what the match holds. Harmless: what does nothing in the match and needn't be said, a `=` and a value for that one alone, with `*` as in a file's name. */
	FPurrProbe(UWorld* InWorld, TArray<FString> InFields, TConstArrayView<const TCHAR*> InHarmless);

	TArray<FString> Fields;
	FString Setup;                          // What the object is in, for the log
	TMap<const UClass*, UObject*> Another;  // For a setting that names an object of the class. None where it isn't here
	const UClass* From = nullptr;           // Only the settings of this class and those that derive from it, where another setup has the rest
	const UClass* But = nullptr;            // ...or all but those

	/** What the build says of the level as it is. */
	FString Said() const { return Ask().Said; }
	/** What the match has of it. */
	FString Told() const { return Ask().Purr; }
	void Each(UObject* Of);
	/** Each setting has to do something, be said or be harmless, and so many have to have been there. Warned: those to be said, by class and path. */
	void Judge(TConstArrayView<FString> Warned, int32 Least) const;

private:
	struct FTold
	{
		FString Purr, Said;
	};
	// What a setting came to, in all there is of it: each value it was given
	struct FCame
	{
		TSet<FString> Nothing, Something;
		bool bSaid = false;
		bool bEach = false; // Each of its values is something of its own, as an enum's are

		TArray<FString> Lost() const;
	};

	// A setting that has to have a value for another to be there at all
	struct FNeed
	{
		FProperty* Is;
		void* At;
		FString Value;
	};

	FTold Ask() const;
	TArray<FString> Others(const FProperty* Its, const void* At) const;
	void One(FProperty* Member, FProperty* Leaf, void* At, const FString& Path, const TArray<FNeed>& Needs);
	void In(FProperty* Member, const UStruct* Is, void* Container, const FString& Path, const FString& Above, const TArray<FNeed>& Needs);
	static TArray<FNeed> Needed(const FProperty* Its, const UStruct* In, void* Container);
	bool IsHarmless(const FString& Key) const;

	UWorld* World;
	TConstArrayView<const TCHAR*> Harmless;
	TMap<FString, FCame> Came; // By the class that has the setting, and its path
	UObject* Of = nullptr;
	FTold Base; // Of the level as it is
	int32 Count = 0;
};
