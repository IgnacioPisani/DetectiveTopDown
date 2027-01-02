#include "EvidenceSubsystem.h"
#include "Engine/TextureRenderTarget2D.h"

void UEvidenceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Slots.SetNum(NumSlots);
}

void UEvidenceSubsystem::RequestEvidence(FName EvidenceId)
{
	if (!EvidenceId.IsNone())
	{
		Requested.Add(EvidenceId);
	}
}

void UEvidenceSubsystem::CancelEvidenceRequest(FName EvidenceId)
{
	Requested.Remove(EvidenceId);
}

void UEvidenceSubsystem::ClearEvidence()
{
	Requested.Reset();
	Pinned.Reset();
	for (FEvidenceSlot& S : Slots)
	{
		S.bCaptured = false;
		S.bSeen = false;
		S.Id = NAME_None;
		S.Title = FText::GetEmpty();
	}
	OnEvidenceChanged.Broadcast();
}

void UEvidenceSubsystem::PinEvidence(FName EvidenceId)
{
	if (IsCaptured(EvidenceId) && !Pinned.Contains(EvidenceId))
	{
		Pinned.Add(EvidenceId);
		OnEvidenceChanged.Broadcast();
	}
}

bool UEvidenceSubsystem::IsCaptured(FName EvidenceId) const
{
	for (const FEvidenceSlot& S : Slots)
	{
		if (S.bCaptured && S.Id == EvidenceId) return true;
	}
	return false;
}

int32 UEvidenceSubsystem::ResolveSlot(int32 Preferred) const
{
	if (Slots.IsValidIndex(Preferred) && !Slots[Preferred].bCaptured)
	{
		return Preferred;
	}
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (!Slots[i].bCaptured) return i;
	}
	return INDEX_NONE;
}

UTextureRenderTarget2D* UEvidenceSubsystem::GetOrCreateRenderTarget(int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex)) return nullptr;

	if (!Slots[SlotIndex].Image)
	{
		UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(this);
		RT->RenderTargetFormat = RTF_RGBA8;
		RT->ClearColor = FLinearColor::Black;
		RT->bAutoGenerateMips = false;
RT->InitAutoFormat(FrameWidth, FrameHeight);
		RT->UpdateResourceImmediate(true);
		Slots[SlotIndex].Image = RT;
	}
	return Slots[SlotIndex].Image;
}

UTextureRenderTarget2D* UEvidenceSubsystem::GetCaptureRenderTarget()
{
	if (!CaptureRT)
	{
		CaptureRT = NewObject<UTextureRenderTarget2D>(this);
		CaptureRT->RenderTargetFormat = RTF_RGBA8;
		CaptureRT->ClearColor = FLinearColor::Black;
		CaptureRT->bAutoGenerateMips = false;
		CaptureRT->InitAutoFormat(CaptureSize, CaptureSize);
		CaptureRT->UpdateResourceImmediate(true);
	}
	return CaptureRT;
}

void UEvidenceSubsystem::CommitEvidence(FName EvidenceId, const FText& Title, int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex)) return;

	FEvidenceSlot& S = Slots[SlotIndex];
	S.bCaptured = true;
	S.bSeen = false;
	S.Id = EvidenceId;
	S.Title = Title;

	Requested.Remove(EvidenceId);

	OnEvidenceChanged.Broadcast();
	OnEvidenceCaptured.Broadcast(EvidenceId, SlotIndex);
}

void UEvidenceSubsystem::MarkEvidenceSeen(int32 SlotIndex)
{
	if (Slots.IsValidIndex(SlotIndex))
	{
		Slots[SlotIndex].bSeen = true;
	}
}