#include "VictimFileSubsystem.h"
#include "Engine/Texture2D.h"

void UVictimFileSubsystem::SetVictimName(const FText& NewName)
{
	VictimName = NewName;
	OnVictimDataChanged.Broadcast();
}

void UVictimFileSubsystem::SetVictimAge(int32 NewAge)
{
	VictimAge = FMath::Max(-1, NewAge);
	OnVictimDataChanged.Broadcast();
}

void UVictimFileSubsystem::SetVictimPhoto(UTexture2D* NewPhoto)
{
	VictimPhoto = NewPhoto;
	OnVictimDataChanged.Broadcast();
}

void UVictimFileSubsystem::ClearVictimData()
{
	VictimName = FText::GetEmpty();
	VictimAge = -1;
	VictimPhoto = nullptr;
	OnVictimDataChanged.Broadcast();
}