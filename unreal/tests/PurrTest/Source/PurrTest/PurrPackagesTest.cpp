// The PurrNet Packages window against the purrnet.dev that Godot's and Unreal's are both held to
// (tools/packages_site.mjs, which run.mjs starts on 127.0.0.1), and its steps: $PURRNET_EXPECTED names the file.

#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HttpManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PurrNetPackages.h"
#include "PurrTestCheck.h"
#include "SPurrNetPackages.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FString Plugins;

	// Requests and the sign-in's listener go on with the editor's tick, which a commandlet hasn't
	bool Until(TFunctionRef<bool()> Is, float Seconds = 20)
	{
		const double End = FPlatformTime::Seconds() + Seconds;
		while (!Is() && FPlatformTime::Seconds() < End)
		{
			FHttpModule::Get().GetHttpManager().Tick(0.01f);
			FTSTicker::GetCoreTicker().Tick(0.01f);
			FPlatformProcess::Sleep(0.01f);
		}
		return Is();
	}

	bool Has(const TCHAR* File)
	{
		return IFileManager::Get().FileExists(*(Plugins / File));
	}

	FString Read(const TCHAR* File)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *(Plugins / File));
		return Text;
	}

	void Expect(const FString& Is, const TCHAR* Wanted, const TCHAR* What)
	{
		Check(Is == Wanted, *FString::Printf(TEXT("%s: %s"), What, *Is));
	}

	void Says(const FString& Is, std::initializer_list<const TCHAR*> Parts, const TCHAR* What)
	{
		bool bAll = true;
		for (const TCHAR* Part : Parts)
		{
			bAll &= Is.Contains(Part);
		}
		Check(bAll, *FString::Printf(TEXT("%s: %s"), What, *Is));
	}

	// Where the sign-in's page is
	FString PageOrigin()
	{
		return FPurrNetSite::Api().LeftChop(4); // "/api"
	}

	// One of the site's steps: what is written and deleted by hand, what the window does, and what is there then
	void Step(FPurrNetPackages& Own, const FJsonObject& Is)
	{
		IFileManager& Files = IFileManager::Get();
		const FPurrNetPackage Package = *Own.Find(TEXT("p-purr"));
		const TSharedPtr<FJsonObject>* Fields = nullptr;
		if (Is.TryGetObjectField(TEXT("write"), Fields))
		{
			for (const auto& [Path, Text] : (*Fields)->Values)
			{
				FFileHelper::SaveStringToFile(Text->AsString(), *(Plugins / FString(*Path)));
			}
		}
		TArray<FString> Parts;
		Is.TryGetStringArrayField(TEXT("delete"), Parts);
		for (const FString& Path : Parts)
		{
			Files.Delete(*(Plugins / Path));
			Files.DeleteDirectory(*(Plugins / Path), false, true);
		}
		Own.Problem.Reset();
		FString Version;
		if (Is.TryGetStringField(TEXT("install"), Version))
		{
			Own.Install(Package, *Package.Versions.FindByPredicate([&](const FPurrNetVersion& One) { return One.Version == Version; }));
			Until([&] { return !Own.IsWorking(); });
		}
		else if (Is.HasField(TEXT("remove")))
		{
			Own.Remove(Package);
		}
		else if (Is.HasField(TEXT("clean")))
		{
			Own.Catalog.CleanOld();
		}
		FString Wrong;
		Parts.Reset();
		if (!Is.TryGetStringArrayField(TEXT("says"), Parts) && !Own.Problem.IsEmpty())
		{
			Wrong += TEXT(", it was refused");
		}
		for (const FString& Words : Parts)
		{
			Wrong += Own.Problem.Contains(Words, ESearchCase::CaseSensitive) ? FString() : FString::Printf(TEXT(", it doesn't say \"%s\""), *Words);
		}
		const FString There = Own.Catalog.Installed(Package), Wanted = Is.GetStringField(TEXT("has"));
		Wrong += There == Wanted ? FString() : FString::Printf(TEXT(", the version there is \"%s\", not \"%s\""), *There, *Wanted);
		for (const auto& [Path, Text] : Is.GetObjectField(TEXT("files"))->Values)
		{
			const FString Name(*Path), At = Plugins / Name;
			if (Text->IsNull())
			{
				Wrong += Files.FileExists(*At) || Files.DirectoryExists(*At) ? FString::Printf(TEXT(", %s is there"), *Name) : FString();
			}
			else
			{
				Wrong += Files.FileExists(*At) && Read(*Name).Equals(Text->AsString()) ? FString() : FString::Printf(TEXT(", %s isn't \"%s\""), *Name, *Text->AsString().Left(20));
			}
		}
		Check(Wrong.IsEmpty(), *FString::Printf(TEXT("%s%s (%s)"), *Is.GetStringField(TEXT("what")), *Wrong, *Own.Problem));
		Own.Problem.Reset();
	}

	// What the browser's page does with the listener
	TPair<int32, FString> Browser(const TCHAR* Verb, const FString& Url, const FString& Origin = PageOrigin())
	{
		const TSharedRef<IHttpRequest> Request = FHttpModule::Get().CreateRequest();
		Request->SetVerb(Verb);
		Request->SetURL(Url);
		Request->SetHeader(TEXT("Origin"), Origin);
		Request->ProcessRequest();
		Until([&] { return EHttpRequestStatus::IsFinished(Request->GetStatus()); });
		const FHttpResponsePtr Got = Request->GetResponse();
		return Got ? TPair<int32, FString>(Got->GetResponseCode(), Got->GetHeader(TEXT("Access-Control-Allow-Origin")) + Got->GetHeader(TEXT("Access-Control-Allow-Private-Network")) + Got->GetContentAsString())
			: TPair<int32, FString>(0, TEXT("nothing"));
	}

	void Versions()
	{
		const TCHAR* Order[] = { TEXT("junk"), TEXT("0.9.0"), TEXT("1.0.0-alpha"), TEXT("1.0.0-alpha.1"), TEXT("1.0.0-beta.2"), TEXT("1.0.0-beta.10"), TEXT("1.0.0-beta.x"), TEXT("1.0.0"), TEXT("1.0.10") };
		bool bIn = FPurrNetCatalog::Compare(TEXT("v1.2.3"), TEXT("1.2.3")) == 0;
		for (int32 i = 1; i < UE_ARRAY_COUNT(Order); i++)
		{
			bIn &= FPurrNetCatalog::Compare(Order[i - 1], Order[i]) < 0 && FPurrNetCatalog::Compare(Order[i], Order[i - 1]) > 0;
		}
		Check(bIn, TEXT("versions are in semantic order"));
		Expect(SPurrNetPackages::Plain(TEXT("# 1.2\n\n### Features\r\n* **core:** faster ([abc](https://x/y))\n- two")), TEXT("1.2\n\nFeatures\n  •  core: faster (abc)\n  •  two"), TEXT("release notes read as plain lines"));
	}
}

void CheckPackages()
{
	Plugins = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PackagesTest"));
	IFileManager::Get().DeleteDirectory(*Plugins, false, true);
	FPurrNetSite::Forget();
	Versions();

	const TSharedRef<FPurrNetPackages> Own = MakeShared<FPurrNetPackages>(Plugins);
	TArray<FString> Told;
	Own->Done.AddLambda([&Told](const TArray<FPurrNetPackage>& Packages, bool bRemoved)
	{
		for (const FPurrNetPackage& One : Packages)
		{
			Told.Add((bRemoved ? TEXT("-") : TEXT("+")) + One.Folder);
		}
	});
	const auto Idle = [&] { return Until([&] { return !Own->IsWorking(); }); };
	const auto Version = [&](const TCHAR* Id, const TCHAR* Which) { return *Own->Find(Id)->Versions.FindByPredicate([&](const FPurrNetVersion& One) { return One.Version == Which; }); };
	const auto Install = [&](const TCHAR* Id, const TCHAR* Which)
	{
		const FPurrNetPackage Package = *Own->Find(Id);
		Own->Install(Package, Version(Id, Which));
		Idle();
		return Own->Problem;
	};
	const auto Now = [&](const TCHAR* Id) { return Own->Catalog.Installed(*Own->Find(Id)); };

	Own->Refresh();
	Idle();
	FString Names, Order;
	for (const FPurrNetPackage& One : Own->Packages)
	{
		Names += One.Folder + TEXT(" ");
	}
	Expect(Names, TEXT("Purr Extra "), TEXT("only Unreal's packages are listed, not a hidden one or one with a bad folder"));
	if (!Own->Find(TEXT("p-purr")) || !Own->Find(TEXT("p-extra")))
	{
		Check(false, *(TEXT("the list came: ") + Own->ListProblem));
		return;
	}
	for (const FPurrNetVersion& One : Own->Find(TEXT("p-purr"))->Versions)
	{
		Order += One.Version + TEXT(" ");
	}
	FString Text;
	TArray<FString> Newest;
	TSharedPtr<FJsonObject> Expected;
	const TArray<TSharedPtr<FJsonValue>>* Steps = nullptr;
	FFileHelper::LoadFileToString(Text, *FPlatformMisc::GetEnvironmentVariable(TEXT("PURRNET_EXPECTED")));
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Expected) || !Expected->TryGetStringArrayField(TEXT("versions"), Newest) || !Expected->TryGetArrayField(TEXT("steps"), Steps))
	{
		Check(false, TEXT("$PURRNET_EXPECTED names the site's steps: run it with node unreal/tests/run.mjs"));
		return;
	}
	Expect(Order, *(FString::Join(Newest, TEXT(" ")) + TEXT(" ")), TEXT("versions are newest first, without the one that isn't a version"));
	// What every engine's window does with a zip, good or bad, and with what is in its place
	for (const TSharedPtr<FJsonValue>& One : *Steps)
	{
		Step(*Own, *One->AsObject());
	}

	Expect(Install(TEXT("p-purr"), TEXT("0.3.0")), TEXT(""), TEXT("0.3.0 installs"));
	Check(Own->Updates() == 1 && Own->Catalog.UpdateOf(*Own->Find(TEXT("p-purr")))->Version == TEXT("0.4.0"), TEXT("0.4.0 is its update, not a dev version"));
	{
		// Updating must preserve a loaded library even on systems that permit writing to it.
		const FString Library = IPluginManager::Get().FindPlugin(TEXT("Purr"))->GetBaseDir() / TEXT("Native") / FPlatformProcess::GetBinariesSubdirectory() / FString(FPlatformProcess::GetModulePrefix()) + TEXT("purr_unreal.") + FPlatformProcess::GetModuleExtension();
		const FString Held = Plugins / TEXT("Purr/Source/held.txt");
		IFileManager::Get().Copy(*Held, *Library);
		void* Handle = FPlatformProcess::GetDllHandle(*Held);
		Check(Handle != nullptr, TEXT("a library of 0.3.0 is loaded"));
		Own->UpdateAll();
		Idle();
		Check(Read(TEXT("Purr/Source/held.txt")) == TEXT("new"), TEXT("a loaded library is set aside for the new one"));
		Check(Handle && FPlatformProcess::GetDllExport(Handle, TEXT("purr_unreal")), TEXT("the running editor can still use the old library"));
		if (Handle) FPlatformProcess::FreeDllHandle(Handle);
		Own->Catalog.CleanOld();
		Check(!Has(TEXT("Purr/Source/held.txt.purrnet-old")), TEXT("...and gone once nothing holds it"));
	}
	Check(Own->Problem.IsEmpty() && Now(TEXT("p-purr")) == TEXT("0.4.0"), *(TEXT("Update All puts 0.4.0 over it ") + Own->Problem));

	Says(Install(TEXT("p-purr"), TEXT("9.9.7")), { TEXT("Sign In"), TEXT("401") }, TEXT("signed out, a refused download says to sign in"));
	Says(Install(TEXT("p-purr"), TEXT("9.9.6")), { TEXT("membership"), TEXT("403") }, TEXT("a download the account may not have says why"));

	Told.Reset();
	Own->Remove(*Own->Find(TEXT("p-purr")));
	Expect(Install(TEXT("p-extra"), TEXT("1.0.0")), TEXT(""), TEXT("Extra installs"));
	Expect(FString::Join(Told, TEXT(" ")), TEXT("-Purr +Purr +Extra"), TEXT("what Extra needs is installed before it"));
	Expect(Now(TEXT("p-purr")), TEXT("0.4.0"), TEXT("...its newest release"));
	Expect(Now(TEXT("p-extra")), TEXT("1.0.0"), TEXT("...and Extra with it"));

	// The browser's page hands the key over
	const FString Page = Own->SignIn();
	FString Port;
	Page.Split(TEXT("/auth/unity?port="), nullptr, &Port);
	const FString Listener = FString::Printf(TEXT("http://127.0.0.1:%s/"), *Port);
	Check(Own->IsSigningIn() && Page.StartsWith(PageOrigin() + TEXT("/auth/unity?port=")), *(TEXT("Sign In opens purrnet.dev's page: ") + Page));
	TPair<int32, FString> Got = Browser(TEXT("OPTIONS"), Listener + TEXT("?key=x"));
	Check(Got.Key == 204 && Got.Value == PageOrigin() + TEXT("true") && FPurrNetSite::Key().IsEmpty(), *FString::Printf(TEXT("the browser's preflight is answered, and signs nobody in: %d %s"), Got.Key, *Got.Value));
	Got = Browser(TEXT("GET"), Listener);
	Check(Got.Key == 400 && Own->IsSigningIn(), TEXT("a call with no key signs nobody in"));
	Got = Browser(TEXT("GET"), Listener + TEXT("?key=pk_other"), TEXT("https://example.com"));
	Check(Got.Key == 403 && FPurrNetSite::Key().IsEmpty() && Own->IsSigningIn(), TEXT("another page's key signs nobody in"));
	Got = Browser(TEXT("GET"), Listener + TEXT("?key=pk_good%2B1"));
	Check(Got.Key == 200 && Got.Value == PageOrigin() + TEXT("trueok") && FPurrNetSite::Key() == TEXT("pk_good+1") && !Own->IsSigningIn(), TEXT("the key is kept, and the listener stops"));
	Check(Until([&] { return Own->Account == TEXT("Tester") && !Own->IsWorking(); }), TEXT("the account's name is shown"));
	Expect(Install(TEXT("p-purr"), TEXT("0.3.0")), TEXT(""), TEXT("a version installs signed in")); // The site says who got the key
	Expect(Install(TEXT("p-purr"), TEXT("9.9.2")), TEXT(""), TEXT("...and one whose download is sent on to another host"));
	Expect(Now(TEXT("p-purr")), TEXT("0.4.0"), TEXT("...0.4.0"));
	Says(Install(TEXT("p-purr"), TEXT("9.9.7")), { TEXT("Sign Out"), TEXT("401") }, TEXT("signed in, a 401 says the sign-in is no longer good"));

	Own->SignOut();
	Check(FPurrNetSite::Key().IsEmpty() && Own->Account.IsEmpty(), TEXT("Sign Out forgets the key"));
	Idle();
	const auto Paste = [&](const TCHAR* Key)
	{
		Own->PasteKey(Key);
		Until([&] { return !Own->Problem.IsEmpty() || !Own->Account.IsEmpty(); });
		Idle();
		return Own->Problem;
	};
	Says(Paste(TEXT("pk_wrong")), { TEXT("didn't take this API key") }, TEXT("a pasted key purrnet.dev refuses is said"));
	Check(FPurrNetSite::Key().IsEmpty(), TEXT("...and not kept"));
	Own->Problem.Reset();
	Says(Paste(TEXT("pk one\nX-Other: 1")), { TEXT("isn't a PurrNet API key") }, TEXT("a key that would break a header is refused"));
	Own->Problem.Reset();
	Expect(Paste(TEXT("  pk_good+1 ")), TEXT(""), TEXT("a good pasted key signs in"));
	Expect(Own->Account, TEXT("Tester"), TEXT("...as its account"));
	Own->SignOut();
	Idle();
	Own->SignIn(0.2f);
	Until([&] { return !Own->IsSigningIn(); });
	Says(Own->Problem, { TEXT("didn't finish") }, TEXT("a sign-in nobody finishes stops and says so"));
}

namespace
{
	void Words(const TSharedRef<SWidget>& Of, FString& Out)
	{
		if (Of->GetType() == "STextBlock")
		{
			Out += StaticCastSharedRef<STextBlock>(Of)->GetText().ToString() + TEXT("|");
		}
		FChildren* Its = Of->GetAllChildren();
		for (int32 i = 0; i < Its->Num(); i++)
		{
			Words(Its->GetChildAt(i), Out);
		}
	}

	TSharedPtr<SPurrNetPackages> WindowIn(const TSharedRef<SDockTab>& Tab)
	{
		const TSharedRef<SWidget> Its = Tab->GetContent();
		return Its->GetType() == "SPurrNetPackages" ? StaticCastSharedRef<SPurrNetPackages>(Its) : TSharedPtr<SPurrNetPackages>();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrPackagesTest, "Purr.Packages", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrPackagesTest::RunTest(const FString&)
{
	const FToolMenuSection* Tools = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindSection("PurrNet");
	TestTrue("Tools has PurrNet's menu", Tools && Tools->FindEntry("PurrNet"));
	const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(FName("PurrNetPackages"));
	const TSharedPtr<SPurrNetPackages> Window = Tab ? WindowIn(Tab.ToSharedRef()) : nullptr;
	if (!TestTrue("the window opens", Window.IsValid()))
	{
		return false;
	}
	const auto Shown = [&]
	{
		FString Text;
		Words(Window.ToSharedRef(), Text);
		return Text;
	};
	Until([&] { return Shown().Contains(TEXT("Extra")); });
	FString Text = Shown();
	for (const TCHAR* Wanted : { TEXT("PurrNet Packages|"), TEXT("Sign In|"), TEXT("Paste API Key|"), TEXT("Refresh|"), TEXT("CORE|"), TEXT("PurrNet Cheetah|"), TEXT("TOOLS|"), TEXT("Select a package") })
	{
		TestTrue(FString::Printf(TEXT("the window shows %s in %s"), Wanted, *Text), Text.Contains(Wanted));
	}
	Window->Pick(TEXT("p-extra"));
	Text = Shown();
	for (const TCHAR* Wanted : { TEXT("Install Release v1.0.0|"), TEXT("Folder: Plugins/Extra"), TEXT("Needs: PurrNet Cheetah"), TEXT("Release Notes (v1.0.0)|"), TEXT("purrnet.dev/packages/extra") })
	{
		TestTrue(FString::Printf(TEXT("a picked package shows %s in %s"), Wanted, *Text), Text.Contains(Wanted));
	}
	Tab->RequestCloseTab();
	return true;
}
