#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VictimProfileWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;
class USoundBase;

UCLASS()
class UVictimProfileWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// Las texturas de cinta (tus dos PNG). Se elige una por casilla.
	UPROPERTY(EditAnywhere, Category = "Victim|Evidence")
	TArray<TObjectPtr<UTexture2D>> TapeTextures;

	// Inclinación máxima (±grados) de la foto y de la cinta.
	UPROPERTY(EditAnywhere, Category = "Victim|Evidence")
	float PhotoMaxTilt = 3.f;

	UPROPERTY(EditAnywhere, Category = "Victim|Evidence")
	float TapeMaxTilt = 12.f;

	// Desvío horizontal máximo de la cinta, en píxeles.
	UPROPERTY(EditAnywhere, Category = "Victim|Evidence")
	float TapeMaxOffsetX = 12.f;
	
	UPROPERTY(EditAnywhere, Category = "Victim|Evidence", meta = (ClampMin = "1"))
	int32 EvidenceSlotCount = 9;

	UPROPERTY(EditAnywhere, Category = "Victim|Evidence", meta = (ClampMin = "0.01"))
	float EvidenceDevelopTime = 1.5f;
	// --- Datos desconocidos ---
	UPROPERTY(EditAnywhere, Category = "Victim")
	FText UnknownName = FText::FromString(TEXT("???"));

	UPROPERTY(EditAnywhere, Category = "Victim")
	FText UnknownAge = FText::FromString(TEXT("??"));

	// Imagen mientras no hay foto. Si queda vacía, el recuadro se oculta.
	UPROPERTY(EditAnywhere, Category = "Victim")
	TObjectPtr<UTexture2D> PlaceholderPhoto;

	// --- Máquina de escribir (nombre y edad) ---
	UPROPERTY(EditAnywhere, Category = "Victim|Typewriter", meta = (ClampMin = "1"))
	float TypeSpeed = 3.f;

	UPROPERTY(EditAnywhere, Category = "Victim|Typewriter")
	TObjectPtr<USoundBase> TypeSound;

	// --- Efecto de la foto ---
	// Segundos que tarda en desvanecerse la imagen anterior.
	UPROPERTY(EditAnywhere, Category = "Victim|Photo", meta = (ClampMin = "0.01"))
	float PhotoFadeOutTime = 0.25f;

	// Segundos que tarda en "revelarse" la foto nueva.
	UPROPERTY(EditAnywhere, Category = "Victim|Photo", meta = (ClampMin = "0.01"))
	float PhotoDevelopTime = 1.8f;

	// Color con el que arranca el revelado (oscuro/sepia).
	UPROPERTY(EditAnywhere, Category = "Victim|Photo")
	FLinearColor PhotoDevelopStartColor = FLinearColor(0.12f, 0.08f, 0.04f, 1.f);

	// Zoom inicial (1 = sin zoom). Se asienta hasta 1.
	UPROPERTY(EditAnywhere, Category = "Victim|Photo", meta = (ClampMin = "1"))
	float PhotoStartScale = 1.08f;

	UPROPERTY(EditAnywhere, Category = "Victim|Photo")
	TObjectPtr<USoundBase> PhotoRevealSound;

	// Nombres exactos, con Is Variable.
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> Image_Photo;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> TextBlock_Name;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> TextBlock_Age;

private:
	UFUNCTION()
	void RefreshFromData();

	// --- Máquina de escribir reutilizable ---
	struct FTypewriter
	{
		FString Full;
		float Progress = 0.f;
		int32 Shown = 0;
		bool bActive = false;
	};

	UFUNCTION()
	void RefreshEvidence();
	void TickEvidence(float DeltaTime);

	struct FEvidenceAnim
	{
		bool bShown = false;
		float T = 1.f;
	};
	
	TArray<TObjectPtr<UImage>> EvidenceTapes;
	TArray<TObjectPtr<UImage>> EvidenceImages;
	TArray<TObjectPtr<UTextBlock>> EvidenceLabels;
	TArray<FEvidenceAnim> EvidenceAnims;
	
	void StartTyping(FTypewriter& T, UTextBlock* Block, const FText& NewText);
	void TickTyping(FTypewriter& T, UTextBlock* Block, float DeltaTime);

	FTypewriter NameTyper;
	FTypewriter AgeTyper;
	FText LastShownName;
	int32 LastShownAge = -2; // -2 = nunca mostrado

	// --- Transición de foto ---
	enum class EPhotoPhase : uint8 { None, FadeOut, Develop };

	void SetPhotoBrush(UTexture2D* Tex);
	void StartPhotoTransition(UTexture2D* NewPhoto);
	void TickPhoto(float DeltaTime);

	EPhotoPhase PhotoPhase = EPhotoPhase::None;
	float PhotoElapsed = 0.f;
	bool bPhotoInitialized = false;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CurrentPhoto;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> PendingPhoto;
};