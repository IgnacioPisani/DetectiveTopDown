#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "FocusTypes.h"
#include "GameFramework/SpringArmComponent.h"
#include "ClickMovePlayerController.generated.h"
class ASpotLight;
class UFlashlightWidget;
class ARoomCameraPivot;
class UInputMappingContext;
class UInputAction;
class UPickableComponent;
class ACameraActor;
class UFont;
class USoundBase;
class UTextureRenderTarget2D;
class ASceneCapture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPhotoTaken, AActor*, Subject);
// Arriba del archivo, antes de la clase:
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSubSceneStateChanged, bool, bIsEntering);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPhotoModeChanged, bool, bIsEntering);
/**
 * PlayerController del nivel top-down. Maneja:
 *   - Click-to-move normal (NavMesh) cuando no hay nada en el stack de foco.
 *   - Interacción con objetos UPickableComponent.
 *   - Un stack de "capas de foco" (FFocusLayer) que permite anidar estados:
 *     UI sobre sub-escena, examine sobre sub-escena, etc.
 */
UCLASS()
class AClickMovePlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	AClickMovePlayerController();
	/** EvidenceId de la polaroid de la víctima (la que da el teléfono). */
	UPROPERTY(EditDefaultsOnly, Category = "Evidence")
	FName VictimEvidenceId = TEXT("Evid_Victim");

	/** Título de esa polaroid si todavía no se sabe el nombre. */
	UPROPERTY(EditDefaultsOnly, Category = "Evidence")
	FText UnknownVictimTitle = FText::FromString(TEXT("???"));

	/** Aviso al conseguir una foto nueva. */
	UPROPERTY(EditDefaultsOnly, Category = "Evidence")
	FText NewEvidenceText = FText::FromString(TEXT("New evidence. It belongs on the board."));

	float ApproachStoppedTime = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Examine", meta = (ClampMin = "0.05"))
	float ExamineMoveTime = 0.45f;

	// Cuánto se levanta el objeto a mitad del viaje (unidades).
	UPROPERTY(EditDefaultsOnly, Category = "Examine")
	float ExamineArcHeight = 25.f;

	// Fuente del título del polaroid. Si queda vacía, se usa la fuente por defecto del motor.
	UPROPERTY(EditDefaultsOnly, Category = "Photo|Polaroid")
	TObjectPtr<UFont> PolaroidFont;

	// Tamaño máximo del texto (se reduce solo si el título no entra).
	UPROPERTY(EditDefaultsOnly, Category = "Photo|Polaroid", meta = (ClampMin = "0.1"))
	float PolaroidTextScale = 1.6f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo|Polaroid")
	FLinearColor PolaroidTextColor = FLinearColor(0.08f, 0.08f, 0.12f, 1.f);
	
	UPROPERTY(EditDefaultsOnly, Category = "Transition", meta = (ClampMin = "0"))
    float FadeOutTime = 0.10f;
    
    UPROPERTY(EditDefaultsOnly, Category = "Transition", meta = (ClampMin = "0"))
    float FadeHoldTime = 0.05f;
    
    UPROPERTY(EditDefaultsOnly, Category = "Transition", meta = (ClampMin = "0"))
    float FadeInTime = 0.10f;

	UPROPERTY(EditDefaultsOnly, Category = "Examine|Flashlight")
	TSubclassOf<UFlashlightWidget> FlashlightWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "Examine|Flashlight")
	float ExamineLightIntensity = 2000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Examine|Flashlight")
	FLinearColor ExamineLightColor = FLinearColor(1.f, 0.93f, 0.8f, 1.f);

	// Posición de la luz respecto a la cámara: X adelante, Y derecha, Z arriba.
	UPROPERTY(EditDefaultsOnly, Category = "Examine|Flashlight")
	FVector ExamineLightOffset = FVector(0.f, 45.f, -10.f);

	UPROPERTY(EditDefaultsOnly, Category = "Examine|Flashlight", meta = (ClampMin = "0.05"))
	float ExamineLightFadeTime = 0.4f;

	UPROPERTY(EditDefaultsOnly, Category = "Examine|Flashlight")
	float ExamineLightRadius = 450.f;

	UPROPERTY(EditDefaultsOnly, Category = "Examine|Flashlight")
	float ExamineLightInnerCone = 18.f;

	UPROPERTY(EditDefaultsOnly, Category = "Examine|Flashlight")
	float ExamineLightOuterCone = 38.f;

// Los actores con este tag se ocultan mientras dura la cámara en primera persona.
UPROPERTY(EditDefaultsOnly, Category = "Photo")
FName PhotoHideTag = TEXT("PhotoHide");

	UPROPERTY(EditDefaultsOnly, Category = "Photo|Transition", meta = (ClampMin = "0.05"))
	float PhotoZoomTime = 0.35f;

	// Fracción del Ortho Width al final del zoom (menor = más cerca).
	UPROPERTY(EditDefaultsOnly, Category = "Photo|Transition", meta = (ClampMin = "0.05", ClampMax = "1"))
	float PhotoZoomOrthoFactor = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo|Transition")
	float PhotoStartFOV = 100.f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo|Transition", meta = (ClampMin = "0.05"))
	float PhotoSettleTime = 0.25f;
	
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void RefreshRoomVisibility();

	// Corta lo que el jugador esté haciendo mientras se cambia de loop y se lo teletransporta.
	void BeginLoopTransition();
	void EndLoopTransition();
	
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetActiveRoomCamera(ARoomCameraPivot* Pivot);

	UFUNCTION(BlueprintPure, Category = "Interaction")
	EInteractionMode GetCurrentMode() const;

	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool IsFocused() const { return FocusStack.Num() > 0; }

	/** Hay un fundido o un viaje de cámara en curso. */
	bool IsTransitioning() const { return bFadeBusy; }

	/** Centraliza la regla de "¿este pickable puede reaccionar ahora?",
	 *  usada tanto por el click como por el hover. */
	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool CanInteractWithPickable(const UPickableComponent* Pickable) const;
	
	// Dentro de la clase, en la sección public:
	UPROPERTY(BlueprintAssignable, Category = "Post Process")
	FOnSubSceneStateChanged OnSubSceneStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "Post Process")
	FOnPhotoModeChanged OnPhotoModeChanged;

	// Se dispara al sacar una foto. Subject = actor en el centro del encuadre (puede ser null).
	UPROPERTY(BlueprintAssignable, Category = "Photo")
	FOnPhotoTaken OnPhotoTaken;

	UFUNCTION(BlueprintPure, Category = "Photo")
	bool IsInPhotoMode() const { return bPhotoMode; }

	// Útil para llamarlo desde otros sistemas (ej. antes de teletransportar).
	void ExitPhotoMode();

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	TSubclassOf<UUserWidget> PhotoHUDClass;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoEyeHeight = 160.f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoFOV = 70.f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoLookSpeed = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoInitialOrthoWidth = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoMinPitch = -50.f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoMaxPitch = 50.f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoCooldown = 0.7f;

	/** Exposición de la foto, en pasos de luz. La pantalla usa 0.7; más alto, foto más clara. */
	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoExposure = 3.f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	float PhotoTraceDistance = 2500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Photo")
	TObjectPtr<USoundBase> PhotoShutterSound;
protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float RoomCameraBlendTime = 0.75f;

	TWeakObjectPtr<ARoomCameraPivot> ActiveRoomPivot;

	UFUNCTION()
	void OnVictimDataDiscovered();

	class UEvidenceCaptionWidget* GetCaption();

	UPROPERTY(Transient)
	TObjectPtr<class UEvidenceCaptionWidget> Caption;

	/** Tablero que se está usando (la capa de arriba es su sub-escena). */
	UPROPERTY(Transient)
	TObjectPtr<class AEvidenceBoard> ActiveBoard;

UPROPERTY(EditDefaultsOnly, Category = "Camera")
float CameraRotationStepDegrees = 45.f;

UPROPERTY(EditDefaultsOnly, Category = "Camera")
float CameraRotationInterpSpeed = 8.f;

void OnRotateCameraLeft();
void OnRotateCameraRight();
void RotateCameraStep(float DeltaYaw);

	
float TargetCameraYaw = 0.f;
TWeakObjectPtr<USpringArmComponent> CachedCameraBoom;
	// ---------------- Input ----------------
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	/** Click simple: mover personaje / interactuar con un pickeable. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ClickAction;

	/** Mantener presionado el click, usado para arrastrar y rotar en modo Examine. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ClickHoldAction;

	/** Movimiento del mouse (Vector2D), usado en Examine y en la sub-escena. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	/** Escape / botón de cancelar: cierra la capa de foco actual. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> CancelAction;
		
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> RotateCameraLeftAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> RotateCameraRightAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> MouseLookMappingContext;

	// ---------------- Click-to-move ----------------
	UPROPERTY(EditDefaultsOnly, Category = "ClickToMove")
	float ShortPressThreshold = 0.3f;

	FVector CachedDestination = FVector::ZeroVector;
	float FollowTime = 0.f;
	bool bMoveClick = false; // el click en curso es para caminar, no para usar un objeto

	void OnInputStarted();
	void OnSetDestinationTriggered();
	void OnSetDestinationReleased();
	
	void OnClickPressed();
	void OnClickHoldStarted();
	void OnClickHoldReleased();
	void OnLook(const FInputActionValue& Value);
	void OnCancel();
	void ApplyPersistentMouseCapture();
	void ReleaseMouseCapture();
	// ------------- Interacción con pickeables -------------
	void HandlePickableInteraction(AActor* Target, UPickableComponent* Pickable);

	// ---------------- Stack de foco ----------------
	UPROPERTY()
	TArray<FFocusLayer> FocusStack;
	bool GetFloorLocationUnderCursor(FVector& OutLocation) const;
	bool bIsDraggingExamine = false;

	virtual void PlayerTick(float DeltaTime) override;

	// ... tus funciones existentes ...

	/** Pickable al que el personaje se está acercando caminando, antes de
	 *  disparar su interacción. Null si no hay ninguno pendiente. */
	UPROPERTY()
	TWeakObjectPtr<AActor> PendingPickableActor;

	FVector PendingApproachLocation = FVector::ZeroVector;
	bool bHasApproachLocation = false;
	float PendingApproachElapsed = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "ClickToMove")
	float ApproachTimeout = 8.f;

	void InteractOrApproach(AActor* Target, UPickableComponent* Pickable);
	bool ResolveApproachPoint(const UPickableComponent* Pickable, FVector& OutPoint) const;

	void ComposePolaroid(UTexture* Photo, UTextureRenderTarget2D* Target, const FText& Title);
	UPROPERTY()
	TWeakObjectPtr<UPickableComponent> PendingPickableComponent;

	/** Distancia a la que se considera "llegó" al objeto. */
	UPROPERTY(EditDefaultsOnly, Category = "ClickToMove")
	float PickableApproachAcceptanceRadius = 90.f;

	void ClearPendingPickable();

	/** Camina hasta que el centro del personaje llega al punto, no solo el borde de su cápsula. */
	void MoveToApproachPoint(const FVector& Point);

	/** Marca en el piso el punto al que va a caminar el personaje. */
	void ShowClickMarker(const FVector& Destination);

	UPROPERTY(EditAnywhere, Category = "ClickToMove|Marker")
	bool bShowClickMarker = true;

	UPROPERTY(EditAnywhere, Category = "ClickToMove|Marker")
	FLinearColor ClickMarkerColor = FLinearColor(0.6f, 0.36f, 0.18f);

	/** Diámetro de la onda, en unidades. */
	UPROPERTY(EditAnywhere, Category = "ClickToMove|Marker", meta = (ClampMin = "10"))
	float ClickMarkerSize = 120.f;

	/** Duración de la onda, en segundos. */
	UPROPERTY(EditAnywhere, Category = "ClickToMove|Marker", meta = (ClampMin = "0.05"))
	float ClickMarkerTime = 0.8f;

	UPROPERTY(Transient)
	TObjectPtr<class AClickMarker> ClickMarker;

	/** Empieza a girar hacia el objeto pendiente; al terminar, interactúa. */
	void StartFacingPending();
	void TickFacingPending(float DeltaTime);

	/** Velocidad media del giro hacia un objeto antes de usarlo, en grados por segundo. */
	UPROPERTY(EditAnywhere, Category = "Interaction|Facing", meta = (ClampMin = "30"))
	float FaceTurnSpeed = 220.f;

	/** Duración mínima y máxima de ese giro, en segundos. */
	UPROPERTY(EditAnywhere, Category = "Interaction|Facing", meta = (ClampMin = "0"))
	float FaceMinTime = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Interaction|Facing", meta = (ClampMin = "0"))
	float FaceMaxTime = 0.7f;

	bool bFacingPending = false;
	float FaceStartYaw = 0.f;
	float FaceElapsed = 0.f;
	float FaceDuration = 0.f;

void PushShowUI(TSubclassOf<UUserWidget> WidgetClass, bool bLinkedToPrevious = false, AActor* Source = nullptr);	void PushFirstPersonCamera(ACameraActor* Camera, bool bGlide = false);

	/** Lleva la vista hasta Target en CameraGlideTime, bloqueando el input; al llegar llama a OnArrived. */
	void FocusInputOnWidget(UUserWidget* Widget);
	void RefreshHover();
	FTimerHandle FocusWidgetTimer; // interfaz que espera a que llegue la cámara
	void GlideViewTo(AActor* Target, TFunction<void()> OnArrived = nullptr);

	/** Segundos que tarda la cámara en viajar hasta un objeto de la sub-escena (ej: el teléfono) y en volver. */
	UPROPERTY(EditAnywhere, Category = "Camera|Glide", meta = (ClampMin = "0"))
	float CameraGlideTime = 1.1f;

	/** Suavidad del arranque y la frenada: 1 = velocidad constante, 3 = muy marcada. */
	UPROPERTY(EditAnywhere, Category = "Camera|Glide", meta = (ClampMin = "1"))
	float CameraGlideEase = 2.2f;

	void PushSubScene(TSubclassOf<APawn> PawnClass, AActor* EntryPoint);
	bool PushSubSceneAt(TSubclassOf<APawn> PawnClass, const FTransform& Entry);
	void PushEvidenceBoard(class AEvidenceBoard* Board);
	void PushExamine(AActor* TargetActor);
	void GrantVictimData(const UPickableComponent* Pickable);
	/** Cierra la capa de foco más reciente y restaura lo anterior. */
	void PopFocus();
private:

	struct FExamineAnim
	{
		TWeakObjectPtr<AActor> Actor;
		FVector StartLoc = FVector::ZeroVector;
		FVector EndLoc = FVector::ZeroVector;
		FQuat StartQuat = FQuat::Identity;
		FQuat EndQuat = FQuat::Identity;
		float T = 0.f;
		bool bActive = false;
		bool bReturning = false;
	};
	FExamineAnim ExamineAnim;

	void StartFlashlight(const FVector& CamLoc, const FRotator& CamRot, const FVector& ObjectLoc);
	void StopFlashlight();
	void TickFlashlight(float DeltaTime);

	UPROPERTY(Transient)
	TObjectPtr<UFlashlightWidget> FlashlightWidget;

	UPROPERTY(Transient)
	TObjectPtr<ASpotLight> ExamineLight;

	float ExamineLightAlpha = 0.f;
	float ExamineLightTarget = 0.f;

	void StartExamineAnim(AActor* Actor, const FVector& EndLoc, const FQuat& EndQuat, bool bReturning);
	void TickExamineAnim(float DeltaTime);
	void FinishExamineAnim();
	int32 BackgroundHideRefs = 0;
	void SetPhotoBackgroundHidden(bool bHide);
void RunWithFade(TFunction<void()> Action);
bool bFadeBusy = false;
	TArray<TWeakObjectPtr<AActor>> PhotoHiddenActors;
	TArray<TWeakObjectPtr<USceneComponent>> PhotoHiddenComps;
	void EnterPhotoMode();
	void TakePhoto();
	void TickPhotoLook();
	bool TryCaptureEvidence();
	enum class EPhotoTrans : uint8 { None, ZoomIn, Settle, ZoomOut };
	EPhotoTrans PhotoTrans = EPhotoTrans::None;
	float PhotoTransT = 0.f;
	FVector PhotoInitialPivotLoc = FVector::ZeroVector;
	FVector PhotoFocusOffset = FVector::ZeroVector; // del centro de la vista al personaje, en el plano de la cámara

	// Factor 1 = zoom normal, PhotoZoomOrthoFactor = zoom cerrado. Ajusta ortho width y posición del pivote.
	void SetPhotoZoom(ARoomCameraPivot* Pivot, float Factor);
	void TickPhotoTransition(float DeltaTime);
	void CutToPhotoCamera();
	UFUNCTION()
	void OnEvidenceCaptured(FName EvidenceId, int32 SlotIndex);

	UPROPERTY(Transient)
	TObjectPtr<ASceneCapture2D> PhotoCaptureActor;
	bool bPhotoMode = false;
	float LastPhotoTime = -100.f;
	FRotator PhotoRot;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> PhotoCameraActor;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> PhotoHUD;
};