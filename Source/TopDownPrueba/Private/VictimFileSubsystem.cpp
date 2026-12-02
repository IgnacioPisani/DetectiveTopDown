#include "VictimFileSubsystem.h"
#include "Engine/Texture2D.h"

void UVictimFileSubsystem::SetVictimName(const FText& NewName)
{
	const bool bChanged = !VictimName.EqualTo(NewName);
	VictimName = NewName;
	OnVictimDataChanged.Broadcast();
	if (bChanged && !NewName.IsEmpty()) OnVictimDataDiscovered.Broadcast();
}

void UVictimFileSubsystem::SetVictimAge(int32 NewAge)
{
	const int32 Clamped = FMath::Max(-1, NewAge);
	const bool bChanged = VictimAge != Clamped;
	VictimAge = Clamped;
	OnVictimDataChanged.Broadcast();
	if (bChanged && Clamped >= 0) OnVictimDataDiscovered.Broadcast();
}

void UVictimFileSubsystem::SetVictimPhoto(UTexture2D* NewPhoto)
{
	const bool bChanged = VictimPhoto != NewPhoto;
	VictimPhoto = NewPhoto;
	OnVictimDataChanged.Broadcast();
	if (bChanged && NewPhoto) OnVictimDataDiscovered.Broadcast();
}

void UVictimFileSubsystem::ClearVictimData()
{
	VictimName = FText::GetEmpty();
	VictimAge = -1;
	VictimPhoto = nullptr;
	OnVictimDataChanged.Broadcast();
}