// The project's data assets in the match: what simulated C++ reads of each and does with it, held to Unreal's own run of the
// same methods, one that a player sends, and a Blueprint's own class of them read by a graph

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "K2Node_DynamicCast.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrPacketsTest.h"
#include "PurrTestCheck.h"
#include "data-assets/Armory.h"

namespace
{
	template <typename T> T* Asset(const TCHAR* Name, UClass* Class = T::StaticClass())
	{
		T* Made = NewObject<T>(CreatePackage(*(FString(TEXT("/Game/Armory/")) + Name)), Class, Name, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Made);
		return Made;
	}

	template <typename T> T* Item(const TCHAR* Name, const TCHAR* Title, int32 Price, float Weight)
	{
		T* Made = Asset<T>(Name);
		Made->Title = Title;
		Made->Price = Price;
		Made->Weight = Weight;
		return Made;
	}

	void Fill(UObject* Of, const TCHAR* Name, const TCHAR* Value)
	{
		const FProperty* Property = Of->GetClass()->FindPropertyByName(Name);
		Check(Property && Property->ImportText_InContainer(Value, Of, Of, PPF_None), *FString::Printf(TEXT("%s takes %s"), Name, Value));
	}

	void Until(UPurrMatch* Match, int32 Ticks)
	{
		for (int32 Frame = 0; Frame < 60 && Match->GetTick() < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	}

	// A buyer in the level, and one of no match's with the same, whose Work Unreal runs
	struct FBuys
	{
		ABuyer *Shown, *Own;

		FBuys(UWorld* World, UArmoryItem* Item, const TArray<TObjectPtr<UArmoryItem>>& Shop, UArmoryBadge* Badge, int32 Gold)
		{
			Shown = World->SpawnActor<ABuyer>();
			Own = NewObject<ABuyer>();
			for (ABuyer* One : { Shown, Own })
			{
				One->Item = Item;
				One->Shop = Shop;
				One->Badge = Badge;
				One->Gold = Gold;
			}
		}

		bool Same() const
		{
			int32 Off = 0;
			for (int32 k = 0; k < FMath::Max(Own->Said.Num(), Shown->Said.Num()); k++)
			{
				const FString Got = Shown->Said.IsValidIndex(k) ? Shown->Said[k] : TEXT("nothing"), Want = Own->Said.IsValidIndex(k) ? Own->Said[k] : TEXT("nothing");
				if (!Got.Equals(Want, ESearchCase::CaseSensitive))
				{
					Off++;
					UE_LOG(LogTemp, Display, TEXT("PURR_TEST      line %d is '%s', and Unreal's '%s'"), k, *Got, *Want);
				}
			}
			return !Off && Own->Said.Num() > 8 && Shown->Shop == Own->Shop && Shown->Bag.OrderIndependentCompareEqual(Own->Bag) && Shown->Gold == Own->Gold;
		}
	};

	void Bought(UPurrMatch* Match, UWorld* World)
	{
		UArmoryGun* Pistol = Item<UArmoryGun>(TEXT("Pistol"), TEXT("a pistol"), 20, 1.5f);
		UArmoryGun* Rifle = Item<UArmoryGun>(TEXT("Rifle"), TEXT("a rifle"), 45, 4);
		UArmoryBow* Longbow = Item<UArmoryBow>(TEXT("Long-bow 2"), TEXT("a longbow"), 30, 2); // Nothing C++ could name so
		UArmoryPotion* Elixir = Item<UArmoryPotion>(TEXT("Elixir"), TEXT("an \"elixir\""), 5, 0.5f);
		UArmoryBadge* Star = Asset<UArmoryBadge>(TEXT("Star"));
		Pistol->Upgrade = Rifle;
		Pistol->Parts = { { TEXT("barrel"), 1 }, { TEXT("screw"), 6 } };
		Pistol->Charges = { { 3, 0 }, { 7.5f, 15 } };
		Pistol->Bolt = ABolt::StaticClass();
		Rifle->Grip = EGrip::TwoHands;
		Rifle->Charges = { { 12, 0 } };
		Longbow->Draw = 0.75f;
		Longbow->Charges = { { 4, 0 } };
		Elixir->Uses = 3;

		FBuys Gunman(World, Pistol, { Rifle, Elixir, Longbow }, Star, 100), Healer(World, Elixir, { Longbow, Rifle }, nullptr, 65), Archer(World, Longbow, { Elixir }, Star, 20);
		Gunman.Shown->Other = Gunman.Own->Other = Star;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose Actors hold data assets builds"));
		Until(Match, 8);
		for (const FBuys& One : { Gunman, Healer, Archer })
		{
			One.Own->Work();
			Check(One.Same(), *FString::Printf(TEXT("what the match does with %s is what Unreal does"), *One.Own->Item->GetName()));
		}
		Check(Gunman.Shown->Gun == Pistol && Healer.Shown->Gun == Longbow, TEXT("an asset the match set is the project's own on the Actor"));
		int32 Shot = 0;
		for (TActorIterator<ABolt> Bolt(World); Bolt; ++Bolt)
		{
			Shot += Bolt->From == Pistol && Bolt->Hurts == 3;
		}
		Check(Shot == 1, TEXT("what's spawned of an asset's class knows the asset"));

		FOffer Offer;
		Offer.Item = Elixir;
		Offer.Others = { Rifle, nullptr };
		CheckPacketHolds(Match, *FOffer::StaticStruct(), &Offer, TEXT("a packet's data assets"));

		Gunman.Shown->SendCommand<&ABuyer::Order>(Elixir, 1);
		Until(Match, 16);
		Check(Gunman.Shown->Said.Last() == TEXT("bought 3 of an \"elixir\", 81 left, a gun 0"), *FString::Printf(TEXT("a player sends an asset: %s"), *Gunman.Shown->Said.Last()));
		const int32 Lines = Gunman.Shown->Said.Num();
		Gunman.Shown->SendCommand<&ABuyer::Order>(Item<UArmoryPotion>(TEXT("Late"), TEXT("a late one"), 1, 1), 1);
		Until(Match, 24);
		Check(Gunman.Shown->Said.Num() == Lines + 1 && Gunman.Shown->Said.Last() == TEXT("no sale"), TEXT("one made since the build is sent as none, which the Output Log says"));
		Match->Stop();

		Elixir->Price = 9; // As its editor would, not saved yet
		Elixir->Title = TEXT("a stronger elixir");
		for (const FBuys& One : { Healer, Archer })
		{
			One.Shown->Destroy();
		}
		Gunman.Shown->Said.Reset();
		Gunman.Shown->Bag.Reset();
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a changed asset builds again"));
		Until(Match, 8);
		Check(Gunman.Shown->Said.Contains(TEXT("bought 2 of a stronger elixir, 61 left, a gun 0")), TEXT("and the match has what changed"));
		Match->Stop();
		Gunman.Shown->Destroy();
	}

	// A class of them made in the editor, and one of C++'s, in a graph
	void Drawn(UPurrMatch* Match, UWorld* World)
	{
		const FEdGraphPinType Int = FDrawing::Type(S::PC_Int), Text = FDrawing::Type(S::PC_String);
		FDrawing Kind(TEXT("BP_Trinket"), UPrimaryDataAsset::StaticClass());
		for (const TCHAR* Name : { TEXT("Price"), TEXT("Never Read") })
		{
			FBlueprintEditorUtils::AddMemberVariable(Kind.Blueprint, Name, Int);
		}
		FBlueprintEditorUtils::AddMemberVariable(Kind.Blueprint, TEXT("Sold By"), Text);
		FBlueprintEditorUtils::AddMemberVariable(Kind.Blueprint, TEXT("Marks"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
		FBlueprintEditorUtils::AddMemberVariable(Kind.Blueprint, TEXT("Sells"), FDrawing::Type(S::PC_Object, UArmoryItem::StaticClass()));
		UClass* Trinket = Kind.Compile();
		UDataAsset *Locket = Asset<UDataAsset>(TEXT("Locket"), Trinket), *Ring = Asset<UDataAsset>(TEXT("Ring"), Trinket);
		Fill(Locket, TEXT("Price"), TEXT("12"));
		Fill(Locket, TEXT("Sold By"), TEXT("Ann"));
		Fill(Locket, TEXT("Marks"), TEXT("(4,5,6)"));
		Fill(Locket, TEXT("Sells"), TEXT("/Game/Armory/Rifle.Rifle"));
		Fill(Ring, TEXT("Price"), TEXT("30"));

		FFlowDrawing On(TEXT("BP_Stall"), ASimulatedActor::StaticClass());
		On.Variable(TEXT("Has"), FDrawing::Type(S::PC_Object, Trinket));
		On.Variable(TEXT("Gun"), FDrawing::Type(S::PC_Object, UArmoryItem::StaticClass()));
		On.Variable(TEXT("Next"), FDrawing::Type(S::PC_Object, UArmoryItem::StaticClass()));
		for (const TCHAR* Name : { TEXT("Price"), TEXT("Marked"), TEXT("Uses"), TEXT("Upgrades"), TEXT("Misses") }) On.Variable(Name, Int);
		for (const TCHAR* Name : { TEXT("By"), TEXT("Called"), TEXT("Shown") }) On.Variable(Name, Text);
		for (const TCHAR* Name : { TEXT("Rich"), TEXT("Same"), TEXT("Other") }) On.Variable(Name, FDrawing::Type(S::PC_Boolean));
		On.Compile();
		auto Of = [&On](UEdGraphNode* From, const TCHAR* Pin, const TCHAR* Name, UClass* Class) // One of an asset's variables
		{
			UEdGraphNode* Node = On.Add<UK2Node_VariableGet>([Name, Class](UK2Node_VariableGet* Is) { Is->VariableReference.SetExternalMember(Name, Class); });
			On.Wire(From, Pin, Node, TEXT("self"));
			return Node;
		};
		auto Set = [&On](const TCHAR* Name, UEdGraphNode* From, const TCHAR* Pin) { On.Wire(From, Pin, On.Do(On.Set(Name)), Name); };
		auto Asks = [&On](UClass* Class, const TCHAR* Function, const TCHAR* Variable, const TCHAR* Pin)
		{
			UEdGraphNode* Node = On.Call(Class, Function);
			On.Wire(On.Get(Variable), Variable, Node, Pin);
			return Node;
		};
		On.From(On.Event(TEXT("OnSpawned")));
		Set(TEXT("Price"), Of(On.Get(TEXT("Has")), TEXT("Has"), TEXT("Price"), Trinket), TEXT("Price"));
		Set(TEXT("By"), Of(On.Get(TEXT("Has")), TEXT("Has"), TEXT("Sold By"), Trinket), TEXT("Sold By"));
		Set(TEXT("Gun"), Of(On.Get(TEXT("Has")), TEXT("Has"), TEXT("Sells"), Trinket), TEXT("Sells"));
		UEdGraphNode* Second = On.Array(TEXT("Array_Get"));
		On.Wire(Of(On.Get(TEXT("Has")), TEXT("Has"), TEXT("Marks"), Trinket), TEXT("Marks"), Second, TEXT("TargetArray"));
		On.Say(Second, TEXT("Index"), TEXT("1"));
		Set(TEXT("Marked"), Second, TEXT("Item"));
		Set(TEXT("Called"), Asks(UKismetSystemLibrary::StaticClass(), TEXT("GetObjectName"), TEXT("Has"), TEXT("Object")), TEXT("ReturnValue"));
		Set(TEXT("Shown"), Asks(UKismetSystemLibrary::StaticClass(), TEXT("GetDisplayName"), TEXT("Gun"), TEXT("Object")), TEXT("ReturnValue"));
		UEdGraphNode* Rich = Asks(UArmoryItem::StaticClass(), TEXT("Affordable"), TEXT("Gun"), TEXT("self"));
		On.Say(Rich, TEXT("Gold"), TEXT("94")); // Twice 45 and the tax of 2, twice, as it's held in two hands
		Set(TEXT("Rich"), Rich, TEXT("ReturnValue"));
		for (const bool bSame : { true, false })
		{
			UEdGraphNode* Same = Asks(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"), TEXT("Gun"), TEXT("A"));
			GetDefault<S>()->TrySetDefaultObject(*On.Pin(Same, TEXT("B"), EGPD_Input), LoadObject<UObject>(nullptr, bSame ? TEXT("/Game/Armory/Rifle.Rifle") : TEXT("/Game/Armory/Pistol.Pistol")));
			Set(bSame ? TEXT("Same") : TEXT("Other"), Same, TEXT("ReturnValue"));
		}
		UEdGraphNode* Next = On.Do(On.Set(TEXT("Next")));
		GetDefault<S>()->TrySetDefaultObject(*On.Pin(Next, TEXT("Next"), EGPD_Input), LoadObject<UObject>(nullptr, TEXT("/Game/Armory/Pistol.Pistol")));
		Set(TEXT("Upgrades"), Asks(UArmoryItem::StaticClass(), TEXT("Upgrades"), TEXT("Next"), TEXT("self")), TEXT("ReturnValue"));
		UEdGraphNode* Bow = On.Add<UK2Node_DynamicCast>([](UK2Node_DynamicCast* Node) { Node->TargetType = UArmoryBow::StaticClass(); });
		On.Wire(On.Get(TEXT("Gun")), TEXT("Gun"), Bow, TEXT("Object"));
		On.Do(Bow);
		On.From(Bow, TEXT("CastFailed"));
		On.Grow(TEXT("Misses"));
		UEdGraphNode* Gun = On.Add<UK2Node_DynamicCast>([](UK2Node_DynamicCast* Node) { Node->TargetType = UArmoryGun::StaticClass(); });
		On.Wire(On.Get(TEXT("Gun")), TEXT("Gun"), Gun, TEXT("Object"));
		On.Do(Gun);
		Set(TEXT("Uses"), Of(Gun, *CastChecked<UK2Node_DynamicCast>(Gun)->GetCastResultPin()->PinName.ToString(), TEXT("Uses"), UArmoryGun::StaticClass()), TEXT("Uses"));
		ASimulatedActor* Stall = World->SpawnActor<ASimulatedActor>(On.Compile());
		Fill(Stall, TEXT("Has"), TEXT("/Game/Armory/Locket.Locket"));
		const bool bBuilt = FPurrBuild::Build(World);
		for (const UEdGraphNode* Node : On.Graph->Nodes)
		{
			if (Node->bHasCompilerMessage)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
			}
		}
		Check(bBuilt && Match->Start(FString()), TEXT("a graph that reads a Blueprint's own data assets builds"));
		Until(Match, 6);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      costs %d by %s, marked %d, named %s and %s, uses %d, upgrades %d"), Read<int32>(Stall, TEXT("Price")), *Read<FString>(Stall, TEXT("By")), Read<int32>(Stall, TEXT("Marked")),
			*Read<FString>(Stall, TEXT("Called")), *Read<FString>(Stall, TEXT("Shown")), Read<int32>(Stall, TEXT("Uses")), Read<int32>(Stall, TEXT("Upgrades")));
		Check(Read<int32>(Stall, TEXT("Price")) == 12 && Read<FString>(Stall, TEXT("By")) == TEXT("Ann") && Read<int32>(Stall, TEXT("Marked")) == 5, TEXT("a graph reads the variables of a Blueprint's own data asset"));
		Check(Read<TObjectPtr<UObject>>(Stall, TEXT("Has")) == Locket && Read<FString>(Stall, TEXT("Called")) == TEXT("Locket") && Read<FString>(Stall, TEXT("Shown")) == TEXT("Rifle"), TEXT("and its name"));
		Check(Read<bool>(Stall, TEXT("Rich")) && Read<int32>(Stall, TEXT("Upgrades")) == 1, TEXT("calls what C++ gives an asset"));
		Check(Read<bool>(Stall, TEXT("Same")) && !Read<bool>(Stall, TEXT("Other")) && GetNameSafe(Read<TObjectPtr<UObject>>(Stall, TEXT("Next"))) == TEXT("Pistol"), TEXT("takes one set on a pin"));
		Check(Read<int32>(Stall, TEXT("Uses")) == 6 && Read<int32>(Stall, TEXT("Misses")) == 1, TEXT("and casts one, either way"));
		Match->Stop();
		Stall->Destroy();
	}
}

void CheckAssets(UPurrMatch* Match, UWorld* World)
{
	Bought(Match, World);
	Drawn(Match, World);
}
