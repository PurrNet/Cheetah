// What New C++ Class writes for a class that derives from ASimulatedActor or USimulatedComponent: code that purr takes

#include "ClassTemplateEditorSubsystem.h"
#include "Editor.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Simulated.h"

namespace
{
	// As Unreal's wizard fills one in (GameProjectUtils.cpp)
	FString Filled(FString Text, const TCHAR* Name, const TCHAR* Class, const TCHAR* Base)
	{
		const TPair<const TCHAR*, FString> Words[] = { { TEXT("%COPYRIGHT_LINE%"), TEXT("// Mine") }, { TEXT("%BASE_CLASS_INCLUDE_DIRECTIVE%"), TEXT("#include \"Simulated.h\"") }, { TEXT("%UNPREFIXED_CLASS_NAME%"), Name },
			{ TEXT("%CLASS_MODULE_API_MACRO%"), TEXT("GAME_API ") }, { TEXT("%PREFIXED_CLASS_NAME%"), Class }, { TEXT("%PREFIXED_BASE_CLASS_NAME%"), Base }, { TEXT("%MY_HEADER_INCLUDE_DIRECTIVE%"), FString::Printf(TEXT("#include \"%s.h\""), Name) } };
		for (const TPair<const TCHAR*, FString>& Word : Words) Text.ReplaceInline(Word.Key, *Word.Value);
		for (const TCHAR* None : { TEXT("%UCLASS_SPECIFIER_LIST%"), TEXT("%CLASS_FUNCTION_DECLARATIONS%"), TEXT("%CLASS_PROPERTIES%"), TEXT("%PCH_INCLUDE_DIRECTIVE%"), TEXT("%ADDITIONAL_INCLUDE_DIRECTIVES%"),
			TEXT("%CURSORFOCUSLOCATION%"), TEXT("%ADDITIONAL_MEMBER_DEFINITIONS%") }) Text.ReplaceInline(None, TEXT(""));
		return Text;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrNewClassTest, "Purr.NewClass", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrNewClassTest::RunTest(const FString&)
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PurrNewClass"));
	IFileManager::Get().DeleteDirectory(*Folder, false, true);
	UClassTemplateEditorSubsystem* Templates = GEditor->GetEditorSubsystem<UClassTemplateEditorSubsystem>();
	const auto Write = [&](const UClass* Of, const TCHAR* Name, const TCHAR* Class, const TCHAR* Base)
	{
		FString Header, Source;
		FText Why;
		const UClassTemplate* Its = Templates->FindClassTemplate(Of);
		if (!TestTrue(FString::Printf(TEXT("New C++ Class has a template of its own for %s %s"), Base, *Why.ToString()), Its && Its->ReadHeader(Header, Why) && Its->ReadSource(Source, Why)))
		{
			return;
		}
		Header = Filled(Header, Name, Class, Base);
		Source = Filled(Source, Name, Class, Base);
		TestFalse(FString::Printf(TEXT("all of it is filled in: %s%s"), *Header, *Source), Header.Contains(TEXT("%")) || Source.Contains(TEXT("%")));
		FFileHelper::SaveStringToFile(Header, *(Folder / TEXT("Source") / Name + TEXT(".h")));
		FFileHelper::SaveStringToFile(Source, *(Folder / TEXT("Source") / Name + TEXT(".cpp")));
	};
	Write(ASimulatedActor::StaticClass(), TEXT("Crate"), TEXT("ACrate"), TEXT("ASimulatedActor"));
	Write(USimulatedComponent::StaticClass(), TEXT("Health"), TEXT("UHealth"), TEXT("USimulatedComponent"));
	int32 Code = -1;
	FString Said, Wrong, Purr;
	FPlatformProcess::ExecProcess(*FPlatformMisc::GetEnvironmentVariable(TEXT("PURR")), *FString::Printf(TEXT("unreal \"%s/Source\" -o \"%s/Purr\""), *Folder, *Folder), &Code, &Said, &Wrong);
	FFileHelper::LoadFileToString(Purr, *(Folder / TEXT("Purr") / TEXT("game.purr")));
	TestTrue(FString::Printf(TEXT("purr takes both as they are: %s%s"), *Said, *Wrong), Code == 0 && Purr.Contains(TEXT("system ACrate_Step")) && Purr.Contains(TEXT("system UHealth_Step")));
	return true;
}
