// Packets one player's machine sends others' beside the match: what they hold and what they can't, who hears them, the
// Blueprint nodes, and two machines that talk (CheckPacketsBetween, which the tests of two Unreals call)

#include "PurrPacketsTest.h"

#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "K2Node_PacketEvent.h"
#include "PurrAgain.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrJoinTest.h"
#include "PurrPacketNodes.h"
#include "PurrTestCheck.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/StructOnScope.h"

// The plugin's own (PurrPacketFields.h)
class PURR_API FPurrPacketFields
{
public:
	static FString ShapeOf(const UScriptStruct& Struct, FString& Why);
	static bool Write(const UPurrMatch& Match, const UScriptStruct& Struct, const void* From, TArray<uint8>& To, FString& Why);
	static bool Read(const UPurrMatch& Match, const UScriptStruct& Struct, void* To, TConstArrayView<uint8> From);
};

namespace
{
	FWave Wave()
	{
		FWave Its;
		Its.Sequence = 65000;
		for (int32 i = 0; i < 80; i++) Its.Data.Add(uint8(i * 7));
		Its.bOn = Its.bSecond = true;
		Its.Small = -100;
		Its.Large = MIN_int64;
		Its.Whole = MAX_uint32;
		Its.Half = 0.1f;
		Its.Exact = 0.1;
		Its.Tune = ETune::Loud;
		Its.Words = TEXT("Schönen Tag, 猫!");
		Its.Name = TEXT("Reed_12");
		Its.Place = FVector(1, -2.5, 1e6);
		Its.Four = FVector4(1, 2, 3, 4);
		Its.Turn = FQuat(0, 0, 1, 0);
		Its.Way = FRotator(10, 20, 30);
		Its.Color = FColor(1, 2, 3, 4);
		Its.Who = FPlayerID{ 300 };
		FReed Reed;
		Reed.Names = { TEXT("a"), NAME_None };
		Reed.At = FVector2D(3, 4);
		Its.Reeds = { Reed, FReed() };
		Its.Seen = { 5, -6, 7 };
		Its.ByName.Add(TEXT("first"), Reed);
		Its.Maybe = 0.0f;
		Its.Fixed[0] = 1;
		Its.Fixed[2] = -3;
		return Its;
	}

	bool Same(const UScriptStruct& Struct, const void* A, const void* B)
	{
		return Struct.CompareScriptStruct(A, B, PPF_None);
	}

	FString Refusal(const UScriptStruct* Struct)
	{
		FString Why;
		return FPurrPacketFields::ShapeOf(*Struct, Why).IsEmpty() ? Why : FString();
	}

	UEdGraphNode* Hears(FDrawing& On, UScriptStruct* Packet)
	{
		return On.Add<UK2Node_PacketEvent>([Packet](UK2Node_PacketEvent* Node) { Node->Packet = Packet; });
	}

	/** A Blueprint that keeps the note it hears last and who said it, and sends one of its own from Say: to everyone, and to that player by name. */
	UBlueprint* Talker(const TCHAR* Name, UClass* Of)
	{
		FFlowDrawing On(Name, Of);
		On.Variable(TEXT("Heard"), FDrawing::Type(S::PC_Struct, FRemark::StaticStruct()));
		On.Variable(TEXT("Says"), FDrawing::Type(S::PC_Struct, FRemark::StaticStruct()));
		On.Variable(TEXT("Whispers"), FDrawing::Type(S::PC_Struct, FRemark::StaticStruct()));
		On.Variable(TEXT("From"), FDrawing::Type(S::PC_Struct, FPlayerID::StaticStruct()));
		On.Variable(TEXT("Sent"), FDrawing::Type(S::PC_Boolean));
		On.Compile();
		UEdGraphNode* Heard = Hears(On, FRemark::StaticStruct());
		On.From(Heard);
		On.Wire(Heard, TEXT("Packet"), On.Do(On.Set(TEXT("Heard"))), TEXT("Heard"));
		On.Wire(Heard, TEXT("Sender"), On.Do(On.Set(TEXT("From"))), TEXT("From"));
		On.Custom(TEXT("Say"));
		UEdGraphNode* Sends = On.Do(On.Call(UPurrPacketNodes::StaticClass(), TEXT("SendPacket")));
		On.Wire(On.Get(TEXT("Says")), TEXT("Says"), Sends, TEXT("Packet"));
		On.Keep(TEXT("Sent"), Sends);
		On.Custom(TEXT("Whisper"));
		UEdGraphNode* Tells = On.Do(On.Call(UPurrPacketNodes::StaticClass(), TEXT("SendPacketToPlayer")));
		On.Wire(On.Get(TEXT("Whispers")), TEXT("Whispers"), Tells, TEXT("Packet"));
		On.Wire(On.Get(TEXT("From")), TEXT("From"), Tells, TEXT("Player"));
		On.Keep(TEXT("Sent"), Tells);
		On.Compile();
		return On.Blueprint;
	}

	template <typename T> T& Its(UObject* Of, const TCHAR* Variable)
	{
		const FProperty* Property = Of->GetClass()->FindPropertyByName(Variable);
		check(Property);
		return *Property->ContainerPtrToValuePtr<T>(Of);
	}

	void Runs(UObject* Of, const TCHAR* Event)
	{
		Of->ProcessEvent(Of->FindFunctionChecked(Event), nullptr);
	}

	void Wrongs(UPurrMatch* Match, UWorld* World)
	{
		const FString Text = Refusal(FSpoken::StaticStruct()), Hollow = Refusal(FHolding::StaticStruct()), Picture = Refusal(FPicture::StaticStruct());
		Check(Text.StartsWith(TEXT("FSpoken.Words's items is a FText, which a packet can't hold. An FText is in this machine's own language: send an FString.")), *(TEXT("an FText is refused by its place: ") + Text));
		Check(Hollow.StartsWith(TEXT("FHolding.Nothing is a FHollow, which has no UPROPERTY that is sent")), *(TEXT("and a struct nothing of which is sent: ") + Hollow));
		Check(Picture.Contains(TEXT("FPicture.Of is a ")) && Picture.Contains(TEXT("which a packet can't hold. Use numbers")), *(TEXT("and an asset the match has nothing of: ") + Picture));

		FListens Hears;
		const FRemark Note;
		Check(!Match->SendPacket(Note) && Hears.Said.Contains(TEXT("SendPacket: this machine is in no match, so FRemark wasn't sent")), TEXT("with no match, a packet isn't sent, and the Output Log says why"));
		Hears.Said.Reset();
		Check(!Match->SendPacket(Note) && Hears.Said.IsEmpty(), TEXT("once, not each frame"));
		TStrongObjectPtr<UPacketEars> Ears(NewObject<UPacketEars>());
		Match->Subscribe<FRemark>(Ears.Get(), &UPacketEars::Heard);
		Match->Subscribe<FRemark>(Ears.Get(), &UPacketEars::Heard);
		Check(Hears.Said.Contains(TEXT("already hears FRemark with that method")), TEXT("a method that hears a packet twice is said to"));
		Hears.Said.Reset();
		Match->Subscribe<FRemark>(static_cast<UPacketEars*>(nullptr), &UPacketEars::Heard);
		Check(Hears.Said.Contains(TEXT("Subscribe to FRemark was given no object")), TEXT("and so is one of no object"));
		Hears.Said.Reset();
		Match->Unsubscribe<FRemark>(Ears.Get(), &UPacketEars::Heard);
		Match->Subscribe<FRemark>(Ears.Get(), &UPacketEars::Heard);
		Match->Subscribe<FRemark>(Ears.Get(), [](FPlayerID, const FRemark&) {});
		Match->Unsubscribe<FRemark>(Ears.Get());
		Match->Subscribe<FRemark>(Ears.Get(), &UPacketEars::Heard);
		Check(Hears.Said.IsEmpty(), TEXT("one that stopped hearing may hear again"));
		Match->Unsubscribe<FRemark>(Ears.Get(), &UPacketEars::Heard);

		// A simulated graph has no packets
		FFlowDrawing On(TEXT("BP_Gossip"), ASimulatedActor::StaticClass());
		On.Variable(TEXT("Count"), FDrawing::Type(S::PC_Int));
		On.Variable(TEXT("Seen"), FDrawing::Type(S::PC_Struct, FRemark::StaticStruct()));
		On.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(On.Blueprint, TEXT("Seen"))].PropertyFlags |= CPF_Transient;
		On.Compile();
		UEdGraphNode* Heard = ::Hears(On, FRemark::StaticStruct());
		On.From(Heard);
		On.Grow(TEXT("Count"));
		On.Compile();
		AActor* Placed = World->SpawnActor<AActor>(On.Blueprint->GeneratedClass);
		Hears.Said.Reset();
		const bool bGrew = FPurrBuild::Build(World);
		Check(!bGrew && Hears.Said.Contains(TEXT("is this machine's, and Count is the match's")), *(TEXT("an On Packet event that changes the match doesn't build: ") + Hears.Said.Left(600)));
		Placed->Destroy();
		On.From(On.Event(TEXT("SimulatedTick")));
		UEdGraphNode* Sends = On.Do(On.Call(UPurrPacketNodes::StaticClass(), TEXT("SendPacket")));
		On.Wire(On.Get(TEXT("Seen")), TEXT("Seen"), Sends, TEXT("Packet"));
		On.Compile();
		Placed = World->SpawnActor<AActor>(On.Blueprint->GeneratedClass);
		Hears.Said.Reset();
		const bool bBuilt = FPurrBuild::Build(World);
		Check(!bBuilt && Hears.Said.Contains(TEXT("Every machine runs this graph, so each would send one")), *(TEXT("a simulated graph that sends one doesn't build: ") + Hears.Said.Left(600)));
		Placed->Destroy();
	}

	void Holds(UPurrMatch* Match, AAgain* Actor)
	{
		FString Why;
		const FString Shape = FPurrPacketFields::ShapeOf(*FWave::StaticStruct(), Why);
		Check(Shape == TEXT("{sequence:u16,data:list(u8),bon:bool,bfirst:bool,bsecond:bool,small:i8,large:i64,whole:u32,half:f32,exact:f64,tune:u8,words:text,name:name,place:vec3,four:vec4,turn:quat,way:rot,")
			TEXT("color:{b:u8,g:u8,r:u8,a:u8},who:player,reeds:list({names:list(name),at:vec2}),seen:set(i32),byname:map(name)({names:list(name),at:vec2}),maybe:maybe(f32),never:maybe(text),fixed:i32*3}"),
			*FString::Printf(TEXT("a packet's shape has each field that is sent: %s %s"), *Shape, *Why));
		Check(FPurrPacketFields::ShapeOf(*FRemark::StaticStruct(), Why) == TEXT("{number:i32,words:text}"), TEXT("and the shape the native bridge gives is a USTRUCT's"));

		FWave Sent = Wave();
		CheckPacketHolds(Match, *FWave::StaticStruct(), &Sent, TEXT("one of each thing a packet holds"));
		const FWave Empty;
		CheckPacketHolds(Match, *FWave::StaticStruct(), &Empty, TEXT("a packet with nothing set"));
		Sent.Left = 9;
		Sent.Out = { TEXT("mine") };
		TArray<uint8> Bytes;
		FWave Back;
		Check(FPurrPacketFields::Write(*Match, *FWave::StaticStruct(), &Sent, Bytes, Why) && FPurrPacketFields::Read(*Match, *FWave::StaticStruct(), &Back, Bytes) && !Back.Left && Back.Out.IsEmpty(),
			TEXT("a field that is NotReplicated or Transient stays on its machine"));
		int32 Taken = 0;
		for (int32 Size = 0; Size < Bytes.Num(); Size++)
		{
			FWave Cut;
			Taken += FPurrPacketFields::Read(*Match, *FWave::StaticStruct(), &Cut, MakeArrayView(Bytes.GetData(), Size));
		}
		FRandomStream Random(12);
		int32 Read = 0;
		for (int32 Try = 0; Try < 20000; Try++) // Another player may send any bytes at all
		{
			TArray<uint8> Other = Bytes;
			for (int32 i = Random.RandRange(1, 6); i > 0; i--) Other[Random.RandHelper(Other.Num())] = uint8(Random.RandHelper(256));
			FWave Any;
			Read += FPurrPacketFields::Read(*Match, *FWave::StaticStruct(), &Any, Other);
		}
		Bytes.Add(0);
		Check(!Taken && Read < 20000 && !FPurrPacketFields::Read(*Match, *FWave::StaticStruct(), &Back, Bytes), *FString::Printf(TEXT("bytes that end early, go on or are no packet's are left (%d of 20000 changed ones read)"), Read));

		FPointing At;
		At.Actor = Actor;
		At.Weak = Actor;
		At.Several = { Actor, nullptr };
		CheckPacketHolds(Match, *FPointing::StaticStruct(), &At, TEXT("a pointer at an Actor of the match"));
		UUserDefinedStruct* Drawn = DrawStruct(TEXT("S_Packet"), { { TEXT("Times"), FDrawing::Type(S::PC_Int), TEXT("7") }, { TEXT("Names"), FDrawing::Type(S::PC_String, nullptr, EPinContainerType::Array) } });
		const FStructOnScope Its(Drawn);
		CheckPacketHolds(Match, *Drawn, Its.GetStructMemory(), TEXT("a structure made in the editor"));

		FListens Said;
		FRemark Note;
		Check(!Match->SendPacket(Note, FPlayerID()) && Said.Said.Contains(TEXT("the player is nobody (0), so FRemark wasn't sent")), TEXT("a packet to nobody isn't sent"));
		Said.Said.Reset();
		Note.Words = FString::ChrN(600, 'a');
		const bool bLong = Match->SendPacket(Note);
		Match->Advance(1 / 60.0f); // What the match itself says comes with the next frame
		Check(!bLong && Said.Said.Contains(TEXT("bytes and a packet holds 512, so it wasn't sent")), *(TEXT("nor is one that's too large: ") + Said.Said));
		Said.Said.Reset();
		Sent.Exact = NAN;
		Check(!Match->SendPacket(Sent) && Said.Said.Contains(TEXT("SendPacket: FWave has a number that is NaN or infinite, so it wasn't sent")), TEXT("nor one with a NaN"));
		Said.Said.Reset();
		At.Actor = NewObject<AAgain>();
		Check(!Match->SendPacket(At) && Said.Said.Contains(TEXT("which isn't in the match, so it wasn't sent")), *(TEXT("nor one that points at an Actor the match hasn't: ") + Said.Said));
		Said.Said.Reset();
		Check(!Match->SendPacket(FSpoken()) && Said.Said.Contains(TEXT("Packets of FSpoken can't be sent or heard: FSpoken.Words's items is a FText")), TEXT("nor one that holds what none can"));
	}
}

void CheckPacketHolds(UPurrMatch* Match, const UScriptStruct& Struct, const void* Value, const TCHAR* What)
{
	FString Why;
	const FString Shape = FPurrPacketFields::ShapeOf(Struct, Why);
	TArray<uint8> Bytes;
	const FStructOnScope Back(&Struct);
	const bool bWritten = !Shape.IsEmpty() && FPurrPacketFields::Write(*Match, Struct, Value, Bytes, Why);
	const bool bRead = bWritten && FPurrPacketFields::Read(*Match, Struct, const_cast<uint8*>(Back.GetStructMemory()), Bytes);
	Check(bRead && Same(Struct, Value, Back.GetStructMemory()), *FString::Printf(TEXT("%s comes back as it was sent, by %d bytes %s"), What, Bytes.Num(), *Why));
}

void CheckPackets(UPurrMatch* Match, UWorld* World)
{
	Wrongs(Match, World);
	UBlueprint* Made = Talker(TEXT("BP_Talker"), AActor::StaticClass());
	const UBlueprintGeneratedClass* Class = CastChecked<UBlueprintGeneratedClass>(Made->GeneratedClass);
	const UPurrPacketHandlers* Handlers = Cast<UPurrPacketHandlers>(UBlueprintGeneratedClass::GetDynamicBindingObject(Class, UPurrPacketHandlers::StaticClass()));
	Check(Handlers && Handlers->Handlers.Num() == 1 && Handlers->Handlers[0].Packet == FRemark::StaticStruct() && Class->FindFunctionByName(Handlers->Handlers[0].Function), TEXT("a Blueprint's class keeps which packet its event hears"));

	AAgain* Its = World->SpawnActor<AAgain>();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level beside packets builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 5; Frame++) Match->Advance(1 / 60.0f);
	Holds(Match, Its);
	Match->Stop();
	Its->Destroy();
}

// Each says a note with a 1 to everyone and one with a 4 to the other by name until it has heard both of the other's in
// every way there is, and then with a 2 too. A 64 goes to a list of no players, and reaches nobody
void CheckPacketsBetween(UPurrMatch* Match, UWorld* World, bool bWhole)
{
	if (!World->AreActorsInitialized())
	{
		World->InitializeActorsForPlay(FURL()); // Else no Actor of it runs a script
		World->BeginPlay();
	}
	UBlueprint* Made = Talker(TEXT("BP_Neighbor"), AActor::StaticClass());
	FDrawing Child(TEXT("BP_NeighborsChild"), Made->GeneratedClass); // Hears by the event it inherits
	AActor* Drawn = World->SpawnActor<AActor>(Made->GeneratedClass);
	AActor* Grown = World->SpawnActor<AActor>(Child.Compile());
	for (AActor* One : { Drawn, Grown }) One->DispatchBeginPlay();
	TStrongObjectPtr<UPacketEars> Ears(NewObject<UPacketEars>()), Deaf(NewObject<UPacketEars>());
	int32 ByLambda = 0;
	Match->Subscribe<FRemark>(Ears.Get(), &UPacketEars::Heard);
	Match->Subscribe<FRemark>(Ears.Get(), [&ByLambda](FPlayerID, const FRemark&) { ByLambda++; });
	Match->Subscribe<FRemark>(Deaf.Get(), &UPacketEars::Heard);
	Match->Unsubscribe<FRemark>(Deaf.Get(), &UPacketEars::Heard);
	if (bWhole) Match->Subscribe<FWave>(Ears.Get(), &UPacketEars::HeardWave);
	const FWave Whole = Wave();
	int32 Heard = 0, HeardDrawn = 0, Frames = 0, After = 0;
	FPlayerID Other;
	const auto Say = [&](int32 Number, TOptional<TArray<FPlayerID>> To)
	{
		FRemark Note;
		Note.Number = Number;
		Note.Words = TEXT("Unreal's");
		return To.IsSet() ? Match->SendPacket(Note, *To) : Match->SendPacket(Note);
	};
	const bool bAll = Until(Match, 40, [&]
	{
		for (const TPair<FPlayerID, FRemark>& One : Ears->Notes)
		{
			Heard |= One.Value.Number;
			Other = One.Key;
		}
		Ears->Notes.Reset();
		HeardDrawn |= Its<FRemark>(Drawn, TEXT("Heard")).Number;
		const bool bHeard = (Heard & 5) == 5 && (HeardDrawn & 5) == 5 && Its<FRemark>(Grown, TEXT("Heard")).Number && (!bWhole || Ears->Waves.Num());
		if (Frames++ % 5) return After > 12; // Not over 60 of a type a second, however fast this runs
		const int32 Too = bHeard ? 2 : 0;
		if (Frames / 5 % 2)
		{
			Its<FRemark>(Drawn, TEXT("Says")).Number = 1 | Too;
			Runs(Drawn, TEXT("Say"));
			Say(64, TArray<FPlayerID>());
		}
		else
		{
			Say(1 | Too, {});
			if (Other.Number)
			{
				Its<FRemark>(Drawn, TEXT("Whispers")).Number = 4 | Too;
				if (Its<FPlayerID>(Drawn, TEXT("From")) == Other) Runs(Drawn, TEXT("Whisper"));
				Say(4 | Too, TArray<FPlayerID>{ Other });
			}
		}
		if (bWhole) Match->SendPacket(Whole);
		After += bHeard && (Heard & 2);
		return After > 12; // So that the other has heard this one's last word
	});
	Check(bAll && Other.Number > 0 && Match->GetPlayers().Contains(Other), *FString::Printf(TEXT("both machines hear each other's packets (%d, in a graph %d, from player %d)"), Heard, HeardDrawn, Other.Number));
	Check(!((Heard | HeardDrawn) & 64), TEXT("and none that went to a list of nobody"));
	Check(ByLambda > 0 && !Deaf->Notes.Num(), TEXT("a lambda hears them, and one that stopped hearing doesn't"));
	Check(!bWhole || (Ears->Waves.Num() && Same(*FWave::StaticStruct(), &Ears->Waves[0].Value, &Whole) && Ears->Waves[0].Key == Other), TEXT("one of each thing a packet holds comes as it was sent"));
	Check(Its<bool>(Drawn, TEXT("Sent")), TEXT("a Send Packet node says that it was sent"));

	for (AActor* One : { Drawn, Grown }) One->Destroy();
	Match->Unsubscribe<FRemark>(Ears.Get());
	ByLambda = 0;
	Say(3, {});
	Until(Match, 1, [] { return false; });
	Check(!ByLambda && !Ears->Notes.Num(), TEXT("an object that hears no more of a packet hears none"));
	Match->Unsubscribe<FWave>(Ears.Get());
}
