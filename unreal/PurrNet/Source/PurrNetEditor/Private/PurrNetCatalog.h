#pragma once

#include "CoreMinimal.h"

class FJsonObject;

struct FPurrNetVersion
{
	FString Id, Version, Channel, Notes; // Channel: "release" or "dev"
};

/** A package for Unreal that purrnet.dev lists: a plugin, which goes into the project's Plugins/<Folder>. */
struct FPurrNetPackage
{
	FString Id, Name, Folder, Slug, Category, Description, Tier;
	TArray<FString> Needs;            // Other packages' ids
	TArray<FPurrNetVersion> Versions; // Newest first
	int32 Order = 0;
	bool bEarly = false, bAccess = true;

	/** The newest of a channel, null for none. */
	const FPurrNetVersion* Newest(const TCHAR* Channel) const;
};

/** What the PurrNet Packages window knows and does apart from the editor. */
class PURRNETEDITOR_API FPurrNetCatalog
{
public:
	/** Plugins: the project's folder of them. */
	explicit FPurrNetCatalog(const FString& InPlugins) : Plugins(InPlugins) {}

	/** Empty, or why purrnet.dev's answer to /packages?engine=unreal can't be read. */
	static FString Parse(const FString& Text, TArray<FPurrNetPackage>& Out);

	/** Below, at or above 0 as A is older than B, the same or newer. One that isn't a version is the oldest. */
	static int32 Compare(const FString& A, const FString& B);

	/** The version the project has of a package, empty for none. */
	FString Installed(const FPurrNetPackage& Package) const;

	/** What an installed package would update to: the newest of the channel it's of, null where it has that. */
	const FPurrNetVersion* UpdateOf(const FPurrNetPackage& Package) const;

	/** Puts a package's zip in place. Empty, or why it isn't: then its version is still the old one's. */
	FString Install(const FString& Zip, const FPurrNetPackage& Package) const;
	FString Remove(const FPurrNetPackage& Package) const;

	/** Removes what an install set aside as the editor had it open, and what one that was killed left. */
	void CleanOld() const;

private:
	static bool IsFolder(const FString& Name);
	FString KeptByGit(const FPurrNetPackage& Package) const; // Why it isn't written over or removed, empty where it may be
	static bool Put(const FString& From, const FString& Path, const FString& Target);
	static bool Drop(const FString& Path);
	static FString DropAllBut(const FString& Folder, const TSet<FString>& Kept); // Empty, or a file that couldn't go

	FString Plugins;
};
