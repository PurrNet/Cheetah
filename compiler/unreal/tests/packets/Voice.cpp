#include "Voice.h"

void ASpeaker::Count()
{
	Said++;
}

void ASpeaker::BeginPlay()
{
	Super::BeginPlay();
	GetGameInstance()->GetSubsystem<UPurrMatch>()->Subscribe<FVoiceFrame>(this, &ASpeaker::Heard);
}

void ASpeaker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FVoiceFrame Frame;
	Frame.Sequence = Next++;
	Frame.Words.Add(TEXT("who"), FString::FromInt(Said));
	GetGameInstance()->GetSubsystem<UPurrMatch>()->SendPacket(Frame, TArray<FPlayerID>{ OwnerId });
}

void ASpeaker::Heard(FPlayerID Sender, const FVoiceFrame& Frame)
{
	Sound = Frame.Data;
}
