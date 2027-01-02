#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EvidenceSubsystem.generated.h"

class UTextureRenderTarget2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEvidenceChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEvidenceCaptured, FName, EvidenceId, int32, SlotIndex);

USTRUCT(BlueprintType)
struct FEvidenceSlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Evidence")
	bool bCaptured = false;

	// Ya se mostró (con animación) en la ficha.
	UPROPERTY(BlueprintReadOnly, Category = "Evidence")
	bool bSeen = false;

	UPROPERTY(BlueprintReadOnly, Category = "Evidence")
	FName Id;

	UPROPERTY(BlueprintReadOnly, Category = "Evidence")
	FText Title;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> Image;
};

UCLASS()
class UEvidenceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

static constexpr int32 NumSlots = 9;
static constexpr int32 FrameWidth = 512;
static constexpr int32 FrameHeight = 600;   // proporción polaroid
static constexpr int32 CaptureSize = 512;   // captura cuadrada temporal

UTextureRenderTarget2D* GetCaptureRenderTarget();
	// Cualquier cambio (para refrescar la ficha).
	UPROPERTY(BlueprintAssignable, Category = "Evidence")
	FOnEvidenceChanged OnEvidenceChanged;

	// Se dispara al guardar una foto de evidencia.
	UPROPERTY(BlueprintAssignable, Category = "Evidence")
	FOnEvidenceCaptured OnEvidenceCaptured;

	// --- Para llamar desde el gameplay ---
	UFUNCTION(BlueprintCallable, Category = "Evidence")
	void RequestEvidence(FName EvidenceId);

	UFUNCTION(BlueprintCallable, Category = "Evidence")
	void CancelEvidenceRequest(FName EvidenceId);

	UFUNCTION(BlueprintCallable, Category = "Evidence")
	void ClearEvidence();

	UFUNCTION(BlueprintPure, Category = "Evidence")
	bool IsRequested(FName EvidenceId) const { return Requested.Contains(EvidenceId); }

	UFUNCTION(BlueprintPure, Category = "Evidence")
	bool IsCaptured(FName EvidenceId) const;

	/** La foto ya está pinchada en su lugar del tablero. */
	UFUNCTION(BlueprintPure, Category = "Evidence")
	bool IsPinned(FName EvidenceId) const { return Pinned.Contains(EvidenceId); }

	UFUNCTION(BlueprintCallable, Category = "Evidence")
	void PinEvidence(FName EvidenceId);

	// --- Uso interno (controller / widget) ---
	bool CanCapture(FName EvidenceId) const { return Requested.Contains(EvidenceId) && !IsCaptured(EvidenceId); }
	int32 ResolveSlot(int32 Preferred) const;
	UTextureRenderTarget2D* GetOrCreateRenderTarget(int32 SlotIndex);
	void CommitEvidence(FName EvidenceId, const FText& Title, int32 SlotIndex);
	void MarkEvidenceSeen(int32 SlotIndex);
	const TArray<FEvidenceSlot>& GetSlots() const { return Slots; }

private:
	UPROPERTY()
	TArray<FEvidenceSlot> Slots;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> CaptureRT;

	UPROPERTY()
	TSet<FName> Requested;

	UPROPERTY()
	TSet<FName> Pinned;
};