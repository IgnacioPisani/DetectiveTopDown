#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EvidenceBoard.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPickableComponent;
class USpotLightComponent;
class UTextureRenderTarget2D;
class UFont;
class USoundBase;
class UEvidenceSubsystem;
class UEvidenceCaptionWidget;
class APlayerController;

/** Un hueco del tablero: una pregunta del caso y la foto que la responde. */
USTRUCT(BlueprintType)
struct FEvidenceBoardNode
{
	GENERATED_BODY()

	/** La foto correcta. Es el EvidenceId del EvidenceComponent del objeto a fotografiar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence")
	FName EvidenceId;

	/** EvidenceId del hueco del que sale este. Aparece cuando ese se resuelve. Vacío = visible desde el principio. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence")
	FName ParentId;

	/** La pista, escrita en el papelito. No conviene nombrar el objeto. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence", meta = (MultiLine = true))
	FText Clue;

	/** Centro del hueco en cm, desde el centro del tablero: X derecha, Y arriba. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence")
	FVector2D Position = FVector2D::ZeroVector;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEvidencePinned, FName, EvidenceId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEvidenceBoardCompleted);

/**
 * Tablero de evidencia. Se usa como la silla (UPickableComponent en modo EnterSubScene): el
 * PlayerController pone la cámara enfrente y le pasa el mouse. Las fotos que sacó el jugador
 * esperan a la derecha; se arrastran al hueco que responden. Cada acierto clava un pin y
 * abre, con un hilo, los huecos que salen de ahí.
 */
UCLASS()
class AEvidenceBoard : public AActor
{
	GENERATED_BODY()

public:
	AEvidenceBoard();

	virtual void Tick(float DeltaTime) override;

	// --- Lo usa el PlayerController ---
	FTransform GetViewTransform() const;
	void BeginUse(APlayerController* PC, UEvidenceCaptionWidget* InCaption);
	void EndUse();
	void PressCursor();
	void ReleaseCursor();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Board")
	TArray<FEvidenceBoardNode> Nodes;

	UPROPERTY(BlueprintAssignable, Category = "Board")
	FOnEvidencePinned OnEvidencePinned;

	/** Todos los huecos resueltos. */
	UPROPERTY(BlueprintAssignable, Category = "Board")
	FOnEvidenceBoardCompleted OnBoardCompleted;

	UFUNCTION(BlueprintPure, Category = "Board")
	bool IsCompleted() const;

	// --- Vista ---
	/** Distancia de la cámara al tablero. */
	UPROPERTY(EditAnywhere, Category = "Board|View", meta = (ClampMin = "50"))
	float ViewDistance = 150.f;

	/** Luz sobre el tablero mientras se usa (0 = sin luz). */
	UPROPERTY(EditAnywhere, Category = "Board|View", meta = (ClampMin = "0"))
	float UseLightIntensity = 9.f;

	// --- Medidas, en cm ---
	/** Centro del corcho respecto del pivote del modelo. */
	UPROPERTY(EditAnywhere, Category = "Board|Layout")
	FVector BoardCenter = FVector(-4.5f, -2.62f, -71.18f);

	UPROPERTY(EditAnywhere, Category = "Board|Layout")
	FVector2D PhotoSize = FVector2D(23.f, 27.f);

	UPROPERTY(EditAnywhere, Category = "Board|Layout")
	FVector2D NoteSize = FVector2D(36.f, 12.f);

	/** Centro y alto de la zona donde esperan las fotos sin pinchar. */
	UPROPERTY(EditAnywhere, Category = "Board|Layout")
	FVector2D TrayCenter = FVector2D(92.f, 0.f);

	UPROPERTY(EditAnywhere, Category = "Board|Layout")
	float TrayHeight = 128.f;

	/** Cuán cerca del hueco hay que soltar la foto. */
	UPROPERTY(EditAnywhere, Category = "Board|Layout")
	float DropRadius = 20.f;

	UPROPERTY(EditAnywhere, Category = "Board|Layout")
	float PinScale = 2.8f;

	UPROPERTY(EditAnywhere, Category = "Board|Layout")
	float ThreadThickness = 0.55f;

	// --- Textos ---
	UPROPERTY(EditAnywhere, Category = "Board|Text")
	FText WrongText;

	UPROPERTY(EditAnywhere, Category = "Board|Text")
	FText NoPhotosText;

	UPROPERTY(EditAnywhere, Category = "Board|Text")
	FText CompletedText;

	UPROPERTY(EditAnywhere, Category = "Board|Text")
	TObjectPtr<UFont> NoteFont;

	// --- Sonidos (opcionales) ---
	UPROPERTY(EditAnywhere, Category = "Board|Sound")
	TObjectPtr<USoundBase> GrabSound;

	UPROPERTY(EditAnywhere, Category = "Board|Sound")
	TObjectPtr<USoundBase> PinSound;

	UPROPERTY(EditAnywhere, Category = "Board|Sound")
	TObjectPtr<USoundBase> WrongSound;

	// --- Modelos ---
	UPROPERTY(EditAnywhere, Category = "Board|Assets")
	TObjectPtr<UStaticMesh> PinMesh;

	UPROPERTY(EditAnywhere, Category = "Board|Assets")
	TObjectPtr<UStaticMesh> PaperMesh;

	UPROPERTY(EditAnywhere, Category = "Board|Assets")
	TObjectPtr<UStaticMesh> ThreadMesh;

	UPROPERTY(EditAnywhere, Category = "Board|Assets")
	TObjectPtr<UMaterialInterface> PaperMaterial;

	UPROPERTY(EditAnywhere, Category = "Board|Assets")
	TObjectPtr<UMaterialInterface> SlotMaterial;

	UPROPERTY(EditAnywhere, Category = "Board|Assets")
	TObjectPtr<UMaterialInterface> ThreadMaterial;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BoardMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPickableComponent> Pickable;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpotLightComponent> UseLight;

private:
	/** Una foto sobre el tablero. Pos: X derecha, Y arriba, Z separación del corcho. */
	struct FPhoto
	{
		FName Id;
		TWeakObjectPtr<UStaticMeshComponent> Comp;
		FVector Pos = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		float Angle = 0.f;
		float GoalAngle = 0.f;
		float Scale = 0.f;
		float Shake = 0.f;
		bool bPinned = false;
	};

	struct FNodeView
	{
		TWeakObjectPtr<UStaticMeshComponent> SlotComp;
		TWeakObjectPtr<UStaticMeshComponent> NoteComp;
		TWeakObjectPtr<UStaticMeshComponent> PinComp;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Thread;
		bool bRevealed = false;
		bool bPinned = false;
		float Reveal = 0.f; // 0..1: primero crece el hilo, después aparecen el hueco y la nota
		float Delay = 0.f;
		float PinT = 0.f;
	};

	UFUNCTION()
	void SyncFromEvidence();

	void ResetViews();
	void RevealNode(int32 Index, bool bInstant);
	void PinNode(int32 Index, bool bInstant);
	void BuildThread(int32 Index);
	void LayoutTray();
	void TickNode(int32 Index, float DeltaTime);
	void TickPhoto(FPhoto& Photo, bool bHeld, bool bHovered, float DeltaTime);
	void UpdateHint();
	void RequestOpenEvidence();

	/** Punto bajo el mouse a cierta separación del corcho, en coordenadas del tablero. */
	bool GetCursorOnBoard(float Lift, FVector2D& Out) const;
	int32 FindPhotoUnder(const FVector2D& Point) const;
	int32 FindOpenSlotNear(const FVector2D& Point) const;
	int32 FindNode(FName EvidenceId) const;
	FVector PinHead(int32 Index) const;

	FVector ToLocal(const FVector& BoardPos) const;
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh, UMaterialInterface* Material);
	void PlacePaper(UStaticMeshComponent* Comp, const FVector& BoardPos, float Angle, const FVector2D& Size) const;
	UTextureRenderTarget2D* DrawNote(const FText& Text);
	void Play(USoundBase* Sound) const;
	UEvidenceSubsystem* GetEvidence() const;

	TArray<FPhoto> Photos;
	TArray<FNodeView> Views;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> NoteTextures;

	UPROPERTY(Transient)
	TObjectPtr<UEvidenceCaptionWidget> Caption;

	TWeakObjectPtr<APlayerController> User;
	FName HeldId;
	FName HoveredId;
	FVector2D GrabOffset = FVector2D::ZeroVector;
};
