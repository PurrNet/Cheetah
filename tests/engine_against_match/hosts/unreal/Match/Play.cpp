// The scenes as a match: the plugin builds the level with purr as Play does, and the match is stepped a tick at a time

#include "Play.h"

#include "Components/ActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Internationalization/Regex.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"

namespace
{
	using namespace Against;

	// The .h and .cpp of a game that a scene has in it, by the classes of its Actors and what those files include
	FString PlaceOf(const FString& File, const FString& Game)
	{
		const FString Cases = FPaths::GameSourceDir() / TEXT("Against/Cases"), Its = Cases / Game / File;
		return FPaths::FileExists(Its) ? Its : Cases / TEXT("all") / File; // What several games have
	}
	TSet<FString> FilesOf(const FScenario& One)
	{
		TSet<FString> Out;
		TArray<FString> Left;
		const auto Needs = [&](const FString& File)
		{
			if (Out.Contains(File) || !FPaths::FileExists(PlaceOf(File, One.Game))) return;
			Out.Add(File);
			Left.Add(File);
		};
		const auto Classes = [&](const UClass* Class)
		{
			for (; Class; Class = Class->GetSuperClass())
				if (Class->HasAnyClassFlags(CLASS_Native)) Needs(FPaths::GetCleanFilename(Class->GetMetaData(TEXT("ModuleRelativePath"))));
		};
		for (const TWeakObjectPtr<AActor>& Actor : One.Actors)
		{
			if (!Actor.IsValid()) continue;
			Classes(Actor->GetClass());
			for (const UActorComponent* Part : Actor->GetComponents()) if (Part) Classes(Part->GetClass());
		}
		for (const FString& File : One.Uses) Needs(File);
		const FRegexPattern Include(TEXT("(?m)^#include \"([^\"]+)\""));
		while (Left.Num())
		{
			const FString File = Left.Pop();
			FString Text;
			FFileHelper::LoadFileToString(Text, *PlaceOf(File, One.Game));
			for (FRegexMatcher Its(Include, Text); Its.FindNext();) Needs(FPaths::GetCleanFilename(Its.GetCaptureGroup(1)));
			Needs(FPaths::GetBaseFilename(File) + TEXT(".cpp"));
		}
		return Out;
	}

	struct FBuilt
	{
		bool bBuilt = false, bPlayed = false;
		TArray<FSaid> Errors, Warnings;
		FString Broken;
	};

	// Each line with a code in it, and which was an error
	struct FHears : FOutputDevice
	{
		FBuilt& To;
		FCriticalSection Lock;
		TArray<FString> Errors;
		explicit FHears(FBuilt& Out) : To(Out) { GLog->AddOutputDevice(this); }
		virtual ~FHears() override { GLog->RemoveOutputDevice(this); }
		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }
		virtual void Serialize(const TCHAR* Line, ELogVerbosity::Type How, const FName& Category) override
		{
			if (Category != TEXT("LogPurr")) return;
			const FScopeLock One(&Lock);
			const bool bError = (How & ELogVerbosity::VerbosityMask) == ELogVerbosity::Error;
			FRegexMatcher Code(FRegexPattern(TEXT("\\b([A-Z]{3}\\d{4})\\b")), Line);
			if (Code.FindNext()) (bError ? To.Errors : To.Warnings).Add({ Code.GetCaptureGroup(1), Line });
			else if (bError) Errors.Add(Line);
		}
	};

	// One level built and played, whatever comes of it
	FBuilt Try(const TArray<FScenario*>& Level)
	{
		FBuilt Out;
		FHears Hears(Out);
		UGameInstance* Game = NewObject<UGameInstance>(GEngine);
		Game->InitializeStandalone();
		UWorld* World = Game->GetWorld();
		int32 Ticks = 0;
		TSet<FString> Files;
		for (int32 i = 0; i < Level.Num(); i++)
		{
			MakeIn(*Level[i], World);
			Files.Append(FilesOf(*Level[i]));
			Ticks = FMath::Max(Ticks, Level[i]->Ticks());
		}
		const FString To = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("AgainstSource"));
		IFileManager::Get().DeleteDirectory(*To, false, true);
		IFileManager::Get().MakeDirectory(*To, true);
		for (const FString& File : Files) IFileManager::Get().Copy(*(To / File), *PlaceOf(File, Level[0]->Game));
		FString Beside; // One more class in every match, which no scene has
		if (FParse::Value(FCommandLine::Get(), TEXT("Beside="), Beside)) IFileManager::Get().Copy(*(To / Beside + TEXT(".h")), *(FPaths::GameSourceDir() / TEXT("Against/Cases/beside") / Beside + TEXT(".h")));
		FPurrBuild::OtherSource = To;
		const double Began = FPlatformTime::Seconds();
		Out.bBuilt = FPurrBuild::Build(World);
		GLog->Flush();
		UE_LOG(LogTemp, Display, TEXT("[against]   %d scenes %s in %.1f s"), Level.Num(), Out.bBuilt ? TEXT("built") : TEXT("refused"), FPlatformTime::Seconds() - Began);
		if (Out.bBuilt) // The level begins with its match built, as Play has it
		{
			UPurrMatch* Match = Game->GetSubsystem<UPurrMatch>();
			Match->SetSeparateThread(false);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			World->GetWorldSettings()->NotifyMatchStarted();
			Out.bPlayed = Match->Start(FString());
			Match->KeepTicks(1); // One that keeps nothing can't be paused, and stepped
			Out.bPlayed = Out.bPlayed && Match->SetPaused(true);
			for (int32 At = 1; At <= Ticks && Out.bPlayed; At++)
			{
				Out.bPlayed = Match->StepTick();
				for (int32 Frame = 0; Frame < 10 && Out.bPlayed && Match->GetTravel().Shown < At; Frame++)
				{
					GFrameCounter++;
					Match->Advance(Tick);
					Out.bPlayed = Match->IsRunning();
				}
				Out.bPlayed = Out.bPlayed && Match->GetTravel().Shown == At;
				if (!Out.bPlayed) Out.Broken = FString::Printf(TEXT("the match stopped in tick %d (at %d)"), At, Match->GetTravel().Shown);
				for (FScenario* One : Level) if (Out.bPlayed && At <= One->Ticks()) One->Read();
			}
			if (!Out.bPlayed && Out.Broken.IsEmpty()) Out.Broken = TEXT("the match doesn't start");
			Match->Stop();
		}
		GLog->Flush();
		FPurrBuild::OtherSource.Reset();
		if (!Hears.Errors.IsEmpty() && (!Out.bPlayed || !Out.Broken.IsEmpty())) Out.Broken += (Out.Broken.IsEmpty() ? TEXT("") : TEXT(": ")) + FString::Join(Hears.Errors, TEXT(" / ")).Left(2000);
		Game->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return Out;
	}

	// The Blueprints that a scene's Actors are of, and those that animate them
	TSet<FString> BlueprintsOf(const FScenario& One)
	{
		TSet<FString> Out;
		const auto Classes = [&Out](const UClass* Class)
		{
			for (; Class; Class = Class->GetSuperClass()) if (Class->ClassGeneratedBy) Out.Add(Class->ClassGeneratedBy->GetName());
		};
		for (const TWeakObjectPtr<AActor>& Actor : One.Actors)
		{
			if (!Actor.IsValid()) continue;
			Classes(Actor->GetClass());
			TInlineComponentArray<USkeletalMeshComponent*> Bodies(Actor.Get());
			for (const USkeletalMeshComponent* Body : Bodies) Classes(Body->AnimClass);
		}
		return Out;
	}

	// Those that what was said names: by a file that isn't every scene's, by an Actor's label or by a Blueprint
	TArray<FScenario*> NamedBy(const TArray<FSaid>& Said, const TArray<FScenario*>& Level)
	{
		TArray<FScenario*> Out;
		for (FScenario* One : Level)
		{
			const TSet<FString> Files = FilesOf(*One), Blueprints = BlueprintsOf(*One);
			if (Said.ContainsByPredicate([&](const FSaid& Line)
			{
				if (Line.Message.Contains(One->Name + TEXT(" "))) return true;
				for (const FString& Name : Blueprints) if (FRegexMatcher(FRegexPattern(TEXT("\\b") + Name + TEXT("\\b")), Line.Message).FindNext()) return true;
				for (const FString& File : Files) if (Line.Message.Contains(File + TEXT("("), ESearchCase::CaseSensitive) || Line.Message.Contains(File + TEXT(":"), ESearchCase::CaseSensitive)) return true;
				return false;
			})) Out.Add(One);
		}
		return Out;
	}

	void PlayAll(const TArray<FScenario*>& Level, TMap<FScenario*, FPlayed>& Out)
	{
		const FBuilt Did = Try(Level);
		if (Did.bPlayed || Level.Num() == 1)
		{
			for (FScenario* One : Level)
			{
				FPlayed& Its = Out.Add(One);
				Its.Warned = Did.Warnings;
				if (Did.bPlayed) continue;
				Its.bRefused = !Did.bBuilt && Did.Errors.Num();
				Its.Refused = Did.Errors;
				Its.Broken = Did.Broken.IsEmpty() ? TEXT("nothing was said") : Did.Broken;
			}
			return;
		}
		// Without those it names, and each of those by itself. Where it names none, half and half
		const TArray<FScenario*> Named = NamedBy(Did.Errors, Level);
		if (Named.Num())
		{
			const TArray<FScenario*> Rest = Level.FilterByPredicate([&Named](FScenario* One) { return !Named.Contains(One); });
			if (Rest.Num()) PlayAll(Rest, Out);
			for (FScenario* One : Named) PlayAll({ One }, Out);
			return;
		}
		const int32 Half = Level.Num() / 2;
		PlayAll(TArray<FScenario*>(Level.GetData(), Half), Out);
		PlayAll(TArray<FScenario*>(Level.GetData() + Half, Level.Num() - Half), Out);
	}
}

TMap<Against::FScenario*, Against::FPlayed> Against::Play(const TArray<FScenario*>& Level)
{
	TMap<FScenario*, FPlayed> Out;
	PlayAll(Level, Out);
	return Out;
}
