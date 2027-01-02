#include "ClickMovePlayerController.h"

#include "AIController.h"
#include "ClickMarker.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "Navigation/PathFollowingComponent.h"
#include "Engine/Font.h"
#include "Engine/Engine.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/Canvas.h"
#include "NavigationPath.h"
#include "VictimFileSubsystem.h"
#include "EvidenceSubsystem.h"
#include "Engine/GameInstance.h"
#include "EvidenceComponent.h"
#include "Engine/SceneCapture2D.h"
#include "FlashlightWidget.h"
#include "TelefonoWidget.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SpotLight.h"
#include "Components/SpotLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "PhotoHUDWidget.h"
#include "EvidenceBoard.h"
#include "EvidenceCaptionWidget.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "RoomCameraPivot.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "PickableComponent.h"
#include "SubSceneFirstPersonPawn.h"

// Distancia que alcanza para interactuar si el personaje frenó antes de llegar al punto
// (por ejemplo, porque algo le tapa el último tramo).
static float GetFallbackApproachRadius(const APawn& Pawn, const UPickableComponent& Pickable)
{
	return 3.f * FMath::Max(Pickable.ApproachAcceptanceRadius, Pawn.GetSimpleCollisionRadius() * 1.2f + 15.f);
}

// Menos que esto no se puede exigir: el personaje puede pasarse del punto entre dos cuadros.
static constexpr float MinApproachRadius = 15.f;

AClickMovePlayerController::AClickMovePlayerController()
{
	bShowMouseCursor = true;
	DefaultMouseCursor = EMouseCursor::Default;
}

void AClickMovePlayerController::SetPhotoZoom(ARoomCameraPivot* Pivot, float Factor)
{
	UCameraComponent* Cam = Pivot ? Pivot->GetCamera() : nullptr;
	if (!Cam || PhotoInitialOrthoWidth <= 0.f)
	{
		return;
	}

	Cam->SetOrthoWidth(PhotoInitialOrthoWidth * Factor);
	// Mantiene al personaje fijo en pantalla mientras cambia el zoom.
	Pivot->SetActorLocation(PhotoInitialPivotLoc + PhotoFocusOffset * (1.f - Factor));
}

bool AClickMovePlayerController::ResolveApproachPoint(const UPickableComponent* Pickable, FVector& OutPoint) const
{
	const APawn* PawnCharacter = GetPawn();
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!PawnCharacter || !Nav || !Pickable || !Pickable->GetOwner())
	{
		return false;
	}

	TArray<FVector> Points;
	Pickable->GetApproachPoints(Points);
	if (Points.Num() == 0)
	{
		Points.Add(Pickable->GetOwner()->GetActorLocation());
	}

	float BestScore = TNumericLimits<float>::Max();
	bool bFound = false;

	const FVector OwnerLocation = Pickable->GetOwner()->GetActorLocation();

	for (const FVector& Pt : Points)
	{
		if (FVector::Dist2D(Pt, OwnerLocation) > 500.f)
		{
			UE_LOG(LogTemp, Warning, TEXT(">>> %s: el punto de acercamiento %s está muy lejos del objeto. ")
				TEXT("ApproachOffsets es relativo al actor, no van coordenadas de mundo."),
				*GetNameSafe(Pickable->GetOwner()), *Pt.ToString());
		}

		FNavLocation Proj;
		if (!Nav->ProjectPointToNavigation(Pt, Proj, FVector(80.f, 80.f, 200.f)))
		{
			continue;
		}

		UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
			GetWorld(), PawnCharacter->GetActorLocation(), Proj.Location, const_cast<APawn*>(PawnCharacter));

		// Longitud del path si existe; si no, distancia recta. Los parciales no se descartan.
		float Score = FVector::Dist2D(PawnCharacter->GetActorLocation(), Proj.Location);
		if (Path && Path->IsValid())
		{
			Score = Path->GetPathLength();
			if (Path->IsPartial())
			{
				Score += 1000.f; // se prefiere un path completo, pero un parcial sirve
			}
		}

		UE_LOG(LogTemp, Warning, TEXT(">>> Resolve: Pt=%s Proj=%s Score=%f Partial=%d"),
			*Pt.ToString(), *Proj.Location.ToString(), Score,
			Path ? (int32)Path->IsPartial() : -1);

		if (Score < BestScore)
		{
			BestScore = Score;
			OutPoint = Proj.Location;
			bFound = true;
		}
	}

	if (bFound)
	{
		UE_LOG(LogTemp, Warning, TEXT(">>> Resolve: GANADOR=%s Score=%f"), *OutPoint.ToString(), BestScore);
	}
	return bFound;
}

void AClickMovePlayerController::MoveToApproachPoint(const FVector& Point)
{
	// Crea el componente de path following si hace falta y deja al personaje en camino.
	UAIBlueprintHelperLibrary::SimpleMoveToLocation(this, Point);

	// SimpleMoveToLocation frena cuando la cápsula toca el destino. Repetimos el pedido
	// sin contar el radio del personaje, para que llegue al punto de verdad.
	const APawn* ControlledPawn = GetPawn();
	UPathFollowingComponent* PathFollowing = FindComponentByClass<UPathFollowingComponent>();
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	const ANavigationData* NavData = Nav && ControlledPawn
		? Nav->GetNavDataForProps(GetNavAgentPropertiesRef(), ControlledPawn->GetNavAgentLocation())
		: nullptr;
	if (!PathFollowing || !NavData)
	{
		return;
	}

	const FPathFindingQuery Query(this, *NavData, ControlledPawn->GetNavAgentLocation(), Point);
	const FPathFindingResult Result = Nav->FindPathSync(Query);
	if (Result.IsSuccessful())
	{
		FAIMoveRequest Request(Point);
		Request.SetAcceptanceRadius(5.f);
		Request.SetReachTestIncludesAgentRadius(false);
		PathFollowing->RequestMove(Request, Result.Path);
	}
}

void AClickMovePlayerController::InteractOrApproach(AActor* Target, UPickableComponent* Pickable)
{
	APawn* PawnCharacter = GetPawn();

	UE_LOG(LogTemp, Warning, TEXT(">>> IOA entrada: Target=%s Walk=%d Pawn=%s Mode=%d Mode(SubScene)=%d"),
		*GetNameSafe(Target),
		Pickable ? (int32)Pickable->bWalkToInteract : -1,
		*GetNameSafe(PawnCharacter),
		(int32)GetCurrentMode(),
		Pickable ? (int32)Pickable->Mode : -1);

	if (Pickable->bWalkToInteract && PawnCharacter && GetCurrentMode() == EInteractionMode::None)
	{
		FVector Point;
		if (!ResolveApproachPoint(Pickable, Point))
		{
			UE_LOG(LogTemp, Warning, TEXT(">>> IOA %s: ResolveApproachPoint FALLÓ (sin punto alcanzable en NavMesh)"), *GetNameSafe(Target));
			return;
		}

		const float Dist = FVector::Dist2D(PawnCharacter->GetActorLocation(), Point);
		UE_LOG(LogTemp, Warning, TEXT(">>> IOA %s: Point=%s Dist=%f Radius=%f"),
			*GetNameSafe(Target), *Point.ToString(), Dist, Pickable->ApproachAcceptanceRadius);

		const float NearRadius = FMath::Max(Pickable->ApproachAcceptanceRadius, MinApproachRadius);
		if (Dist <= NearRadius)
		{
			UE_LOG(LogTemp, Warning, TEXT(">>> IOA %s: ya está cerca (Dist=%f <= %f), interactúa directo"),
				*GetNameSafe(Target), Dist, NearRadius);

			StopMovement();
			if (Pickable->bFaceObjectOnArrival)
			{
				PendingPickableActor = Target;
				PendingPickableComponent = Pickable;
				StartFacingPending();
			}
			else
			{
				HandlePickableInteraction(Target, Pickable);
			}
			return;
		}

		PendingPickableActor = Target;
		PendingPickableComponent = Pickable;
		PendingApproachLocation = Point;
		bHasApproachLocation = true;
		PendingApproachElapsed = 0.f;
		ApproachStoppedTime = 0.f;

		UE_LOG(LogTemp, Warning, TEXT(">>> IOA %s: caminando al punto, esperando llegada"), *GetNameSafe(Target));
		MoveToApproachPoint(Point);
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT(">>> IOA %s: sin acercamiento (Walk=%d, Mode=%d), interacción directa"),
		*GetNameSafe(Target), (int32)Pickable->bWalkToInteract, (int32)GetCurrentMode());
	HandlePickableInteraction(Target, Pickable);
}

void AClickMovePlayerController::StartFlashlight(const FVector& CamLoc, const FRotator& CamRot, const FVector& ObjectLoc)
{
	// Widget del brazo.
	if (FlashlightWidgetClass)
	{
		if (!FlashlightWidget)
		{
			FlashlightWidget = CreateWidget<UFlashlightWidget>(this, FlashlightWidgetClass);
			if (FlashlightWidget) FlashlightWidget->AddToViewport(5);
		}
		if (FlashlightWidget) FlashlightWidget->Show();
	}

	// Luz.
	const FQuat Q = CamRot.Quaternion();
	const FVector LightLoc = CamLoc
		+ Q.GetForwardVector() * ExamineLightOffset.X
		+ Q.GetRightVector() * ExamineLightOffset.Y
		+ Q.GetUpVector() * ExamineLightOffset.Z;
	const FRotator LightRot = (ObjectLoc - LightLoc).Rotation();

	if (!ExamineLight && GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ExamineLight = GetWorld()->SpawnActorDeferred<ASpotLight>(
			ASpotLight::StaticClass(), FTransform(LightRot, LightLoc), nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

		if (ExamineLight)
		{
			USpotLightComponent* C = ExamineLight->SpotLightComponent;
			C->SetMobility(EComponentMobility::Movable);
			ExamineLight->FinishSpawning(FTransform(LightRot, LightLoc));
		}
	}

	if (ExamineLight)
	{
		ExamineLight->SetActorLocationAndRotation(LightLoc, LightRot);

		USpotLightComponent* C = ExamineLight->SpotLightComponent;
		C->SetLightColor(ExamineLightColor);
		C->SetAttenuationRadius(ExamineLightRadius);
		C->SetInnerConeAngle(ExamineLightInnerCone);
		C->SetOuterConeAngle(ExamineLightOuterCone);
		C->SetCastShadows(true);
		C->SetIntensity(ExamineLightAlpha * ExamineLightIntensity);
	}

	ExamineLightTarget = 1.f;
}

void AClickMovePlayerController::StopFlashlight()
{
	ExamineLightTarget = 0.f;

	if (FlashlightWidget)
	{
		FlashlightWidget->Hide(); // cambia a "presionando" y se retira
	}
}

void AClickMovePlayerController::TickFlashlight(float DeltaTime)
{
	if (!ExamineLight)
	{
		return;
	}

	ExamineLightAlpha = FMath::FInterpConstantTo(
		ExamineLightAlpha, ExamineLightTarget, DeltaTime, 1.f / FMath::Max(ExamineLightFadeTime, 0.01f));

	ExamineLight->SpotLightComponent->SetIntensity(ExamineLightAlpha * ExamineLightIntensity);

	if (FlashlightWidget)
	{
		FlashlightWidget->SetFlash(ExamineLightColor, ExamineLightAlpha, ExamineLight);
	}

	if (ExamineLightTarget <= 0.f && ExamineLightAlpha <= 0.f)
	{
		ExamineLight->Destroy();
		ExamineLight = nullptr;
	}
}


void AClickMovePlayerController::SetActiveRoomCamera(ARoomCameraPivot* Pivot)
{
	if (!Pivot || ActiveRoomPivot.Get() == Pivot)
	{
		return;
	}

	// El zoom de la foto se calculó para la habitación vieja: se cierra antes de cambiar.
	if (bPhotoMode)
	{
		ExitPhotoMode();
	}

	// Si había un zoom out en curso, restauramos el pivote viejo ANTES de cambiar de habitación.
	if (PhotoTrans == EPhotoTrans::ZoomOut)
	{
		SetPhotoZoom(ActiveRoomPivot.Get(), 1.f);
		PhotoTrans = EPhotoTrans::None;
		PhotoInitialOrthoWidth = 0.f;
	}

	TWeakObjectPtr<ARoomCameraPivot> OldPivot = ActiveRoomPivot;

	ActiveRoomPivot = Pivot;
	CachedCameraBoom = Pivot->GetCameraBoom();
	TargetCameraYaw = Pivot->GetCameraBoom()->GetRelativeRotation().Yaw;

	// Primera habitación: corte directo desde la cámara del personaje.
	const bool bFirstRoom = !OldPivot.IsValid();
	const float BlendTime = bFirstRoom ? 0.f : RoomCameraBlendTime;

	SetViewTargetWithBlend(Pivot, BlendTime, EViewTargetBlendFunction::VTBlend_EaseInOut);

	Pivot->SetRoomVisible(true);

	if (!OldPivot.IsValid())
	{
		return;
	}

	if (BlendTime <= 0.f)
	{
		// Corte directo: ocultamos la vieja de inmediato.
		OldPivot->HideExcept(Pivot);
	}
	else
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle,
			FTimerDelegate::CreateWeakLambda(this, [this, OldPivot]()
			{
				if (OldPivot.IsValid() && ActiveRoomPivot.Get() != OldPivot.Get())
				{
					OldPivot->HideExcept(ActiveRoomPivot.Get());
				}
			}),
			BlendTime, false);
	}
}

void AClickMovePlayerController::RunWithFade(TFunction<void()> Action)
{
	if (bFadeBusy)
	{
		return;
	}

	if (!PlayerCameraManager || FadeOutTime <= KINDA_SMALL_NUMBER)
	{
		Action();
		return;
	}

	bFadeBusy = true;
	StopMovement();
	ClearPendingPickable();

	PlayerCameraManager->StartCameraFade(0.f, 1.f, FadeOutTime, FLinearColor::Black, false, true);

	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle,
		FTimerDelegate::CreateWeakLambda(this, [this, Action]()
		{
			Action(); // el cambio ocurre con la pantalla en negro

			if (PlayerCameraManager)
			{
				PlayerCameraManager->StartCameraFade(1.f, 0.f, FadeInTime, FLinearColor::Black, false, false);
			}

			// Se libera el input a mitad del fundido de entrada.
			FTimerHandle Release;
			GetWorldTimerManager().SetTimer(Release,
				FTimerDelegate::CreateWeakLambda(this, [this]()
				{
					bFadeBusy = false;
					RefreshHover();
				}),
				FMath::Max(0.01f, FadeInTime * 0.5f), false);
		}),
		FadeOutTime + FadeHoldTime, false);
}


void AClickMovePlayerController::GlideViewTo(AActor* Target, TFunction<void()> OnArrived)
{
	const float Time = FMath::Max(CameraGlideTime, 0.01f);

	bFadeBusy = true;
	StopMovement();
	ClearPendingPickable();
	SetViewTargetWithBlend(Target, Time, EViewTargetBlendFunction::VTBlend_EaseInOut, CameraGlideEase);

	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle,
		FTimerDelegate::CreateWeakLambda(this, [this, OnArrived]()
		{
			bFadeBusy = false;
			RefreshHover();
			if (OnArrived)
			{
				OnArrived();
			}
		}),
		Time, false);
}

void AClickMovePlayerController::RefreshHover()
{
	// Durante la transición no se resalta nada. Al terminar se vuelve a evaluar qué hay bajo
	// el mouse; si no, un objeto que ya estaba ahí no se resalta hasta sacar y volver a entrar.
	if (UPrimitiveComponent* Hovered = CurrentClickablePrimitive.Get())
	{
		UPrimitiveComponent::DispatchMouseOverEvents(Hovered, nullptr);
	}
	CurrentClickablePrimitive = nullptr;
}

void AClickMovePlayerController::BeginLoopTransition()
{
	if (bPhotoMode)
	{
		ExitPhotoMode();
	}
	if (PhotoTrans == EPhotoTrans::ZoomOut)
	{
		SetPhotoZoom(ActiveRoomPivot.Get(), 1.f);
		PhotoTrans = EPhotoTrans::None;
		PhotoInitialOrthoWidth = 0.f;
	}

	StopMovement();
	ClearPendingPickable();
	bMoveClick = false;
	bFadeBusy = true;
}

void AClickMovePlayerController::EndLoopTransition()
{
	bFadeBusy = false;
	RefreshHover();
}

void AClickMovePlayerController::RefreshRoomVisibility()
{
	if (ActiveRoomPivot.IsValid())
	{
		ActiveRoomPivot->SetRoomVisible(true);
	}
}

void AClickMovePlayerController::SetPhotoBackgroundHidden(bool bHide)
{
	if (bHide)
	{
		BackgroundHideRefs++;
		if (BackgroundHideRefs > 1)
		{
			return; // ya están ocultos por otro modo
		}

		TArray<AActor*> Found;
		UGameplayStatics::GetAllActorsWithTag(this, PhotoHideTag, Found);

		for (AActor* A : Found)
		{
			if (!A->IsHidden())
			{
				A->SetActorHiddenInGame(true);
				PhotoHiddenActors.Add(A);
			}

			TArray<USceneComponent*> Comps;
			A->GetComponents<USceneComponent>(Comps);
			for (USceneComponent* C : Comps)
			{
				if (C->IsVisible())
				{
					C->SetVisibility(false);
					PhotoHiddenComps.Add(C);
				}
			}
		}
	}
	else
	{
		BackgroundHideRefs = FMath::Max(0, BackgroundHideRefs - 1);
		if (BackgroundHideRefs > 0)
		{
			return; // todavía hay otro modo que lo necesita
		}

		for (const TWeakObjectPtr<USceneComponent>& C : PhotoHiddenComps)
		{
			if (C.IsValid()) C->SetVisibility(true);
		}
		for (const TWeakObjectPtr<AActor>& A : PhotoHiddenActors)
		{
			if (A.IsValid()) A->SetActorHiddenInGame(false);
		}
		PhotoHiddenComps.Reset();
		PhotoHiddenActors.Reset();
	}
}

void AClickMovePlayerController::GrantVictimData(const UPickableComponent* Pickable)
{
	if (!Pickable) return;

	// Habilita una evidencia para fotografiar.
	if (!Pickable->RequestEvidenceId.IsNone())
	{
		if (UEvidenceSubsystem* Ev = GetGameInstance()->GetSubsystem<UEvidenceSubsystem>())
		{
			Ev->RequestEvidence(Pickable->RequestEvidenceId);
		}
	}

	// Datos de la víctima.
	if (!Pickable->bGivesVictimName && !Pickable->bGivesVictimAge && !Pickable->bGivesVictimPhoto) return;

	if (UVictimFileSubsystem* V = GetGameInstance()->GetSubsystem<UVictimFileSubsystem>())
	{
		if (Pickable->bGivesVictimName)  V->SetVictimName(Pickable->VictimName);
		if (Pickable->bGivesVictimAge)   V->SetVictimAge(Pickable->VictimAge);
		if (Pickable->bGivesVictimPhoto) V->SetVictimPhoto(Pickable->VictimPhoto);
	}
}

void AClickMovePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		if (DefaultMappingContext)
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	
		if (MouseLookMappingContext)
		{
			Subsystem->AddMappingContext(MouseLookMappingContext, 0);
		}
	}
	SetInputMode(FInputModeGameOnly());

	ReleaseMouseCapture();   // <-- top-down empieza SIN captura forzada
	// Si una habitación ya puso su cámara, no la pisamos con la del personaje.
	if (APawn* ControlledPawn = ActiveRoomPivot.IsValid() ? nullptr : GetPawn())
	{
		if (USpringArmComponent* Boom = ControlledPawn->FindComponentByClass<USpringArmComponent>())
		{
			CachedCameraBoom = Boom;
			TargetCameraYaw = Boom->GetRelativeRotation().Yaw;
		}
	}
	if (UVictimFileSubsystem* V = GetGameInstance()->GetSubsystem<UVictimFileSubsystem>())
	{
		V->OnVictimDataDiscovered.AddUniqueDynamic(this, &AClickMovePlayerController::OnVictimDataDiscovered);
	}
	if (UEvidenceSubsystem* Ev = GetGameInstance()->GetSubsystem<UEvidenceSubsystem>())
	{
		Ev->OnEvidenceCaptured.AddUniqueDynamic(this, &AClickMovePlayerController::OnEvidenceCaptured);
	}
}

void AClickMovePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent))
	{
		if (ClickAction)
		{
			EIC->BindAction(ClickAction, ETriggerEvent::Started, this, &AClickMovePlayerController::OnInputStarted);
			EIC->BindAction(ClickAction, ETriggerEvent::Triggered, this, &AClickMovePlayerController::OnSetDestinationTriggered);
			EIC->BindAction(ClickAction, ETriggerEvent::Completed, this, &AClickMovePlayerController::OnSetDestinationReleased);
			EIC->BindAction(ClickAction, ETriggerEvent::Canceled, this, &AClickMovePlayerController::OnSetDestinationReleased);
		}
		if (ClickHoldAction)
		{
			EIC->BindAction(ClickHoldAction, ETriggerEvent::Started, this, &AClickMovePlayerController::OnClickHoldStarted);
			EIC->BindAction(ClickHoldAction, ETriggerEvent::Completed, this, &AClickMovePlayerController::OnClickHoldReleased);
		}
		if (LookAction)
		{
			EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &AClickMovePlayerController::OnLook);
		}
		if (CancelAction)
		{
			EIC->BindAction(CancelAction, ETriggerEvent::Started, this, &AClickMovePlayerController::OnCancel);
		}
		if (RotateCameraLeftAction)
		{
			EIC->BindAction(RotateCameraLeftAction, ETriggerEvent::Started, this, &AClickMovePlayerController::OnRotateCameraLeft);
		}
		if (RotateCameraRightAction)
		{
			EIC->BindAction(RotateCameraRightAction, ETriggerEvent::Started, this, &AClickMovePlayerController::OnRotateCameraRight);
		}
	}
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AClickMovePlayerController::EnterPhotoMode);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this, &AClickMovePlayerController::ExitPhotoMode);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AClickMovePlayerController::TakePhoto);
}

void AClickMovePlayerController::EnterPhotoMode()
{
	if (bFadeBusy) return;
	if (bPhotoMode || GetCurrentMode() != EInteractionMode::None || FocusStack.Num() > 0)
	{
		return;
	}

	APawn* P = GetPawn();
	if (!P || !GetWorld())
	{
		return;
	}

	StopMovement();
	ClearPendingPickable();
	bMoveClick = false;
	if (ClickMarker)
	{
		ClickMarker->Hide(); // que no salga en la foto
	}

	PhotoRot = FRotator(0.f, P->GetActorRotation().Yaw, 0.f);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	PhotoCameraActor = GetWorld()->SpawnActor<ACameraActor>(
		P->GetActorLocation() + FVector(0.f, 0.f, PhotoEyeHeight), PhotoRot, Params);

	if (!PhotoCameraActor)
	{
		return;
	}

	PhotoCameraActor->GetCameraComponent()->SetFieldOfView(PhotoFOV);

	bPhotoMode = true;
	OnPhotoModeChanged.Broadcast(true);

	bShowMouseCursor = false;
	SetInputMode(FInputModeGameOnly());
	ApplyPersistentMouseCapture();

	// El personaje sigue visible durante el zoom; el corte ocurre al final.
	PhotoTransT = 0.f;

	ARoomCameraPivot* Pivot = ActiveRoomPivot.Get();
	UCameraComponent* PivotCam = Pivot ? Pivot->GetCamera() : nullptr;

	if (!Pivot || !PivotCam || PhotoZoomTime <= KINDA_SMALL_NUMBER)
	{
		PhotoTrans = EPhotoTrans::ZoomIn;
		CutToPhotoCamera();
		return;
	}

	// Si veníamos interrumpiendo un ZoomOut previo, conservamos el PhotoInitialOrthoWidth original;
	// si no, leemos el OrthoWidth actual de la cámara de la habitación.
	if (PhotoTrans != EPhotoTrans::ZoomOut || PhotoInitialOrthoWidth <= 0.f)
	{
		PhotoInitialOrthoWidth = PivotCam->OrthoWidth;
		PhotoInitialPivotLoc = Pivot->GetActorLocation();

		// Vector del centro de la vista al personaje, proyectado al plano de la cámara.
		const FVector ToPawn = P->GetActorLocation() - PivotCam->GetComponentLocation();
		const FVector Right = PivotCam->GetRightVector();
		const FVector Up = PivotCam->GetUpVector();
		PhotoFocusOffset = Right * FVector::DotProduct(ToPawn, Right) + Up * FVector::DotProduct(ToPawn, Up);
	}
	PhotoTrans = EPhotoTrans::ZoomIn;
}

void AClickMovePlayerController::CutToPhotoCamera()
{
	if (!PhotoCameraActor)
	{
		return;
	}

	// Devolvemos el pivote a su zoom y posición normales (ya no se ve).
	SetPhotoZoom(ActiveRoomPivot.Get(), 1.f);

	if (APawn* P = GetPawn())
	{
		P->SetActorHiddenInGame(true);
	}

	PhotoCameraActor->GetCameraComponent()->SetFieldOfView(PhotoStartFOV);
	SetViewTargetWithBlend(PhotoCameraActor, 0.f);
	SetPhotoBackgroundHidden(true);

	if (PlayerCameraManager)
	{
		PlayerCameraManager->StartCameraFade(0.7f, 0.f, 0.2f, FLinearColor::Black, false, false);
	}

	if (PhotoHUDClass && !PhotoHUD)
	{
		PhotoHUD = CreateWidget<UUserWidget>(this, PhotoHUDClass);
		if (PhotoHUD)
		{
			PhotoHUD->AddToViewport(10);
		}
	}

	LastPhotoTime = GetWorld()->GetTimeSeconds() - PhotoCooldown + 0.2f;
	PhotoTransT = 0.f;
	PhotoTrans = EPhotoTrans::Settle;
}

void AClickMovePlayerController::TickPhotoTransition(float DeltaTime)
{
	if (PhotoTrans == EPhotoTrans::None)
	{
		return;
	}

	PhotoTransT += DeltaTime;

	ARoomCameraPivot* Pivot = ActiveRoomPivot.Get();
	UCameraComponent* PivotCam = Pivot ? Pivot->GetCamera() : nullptr;

	switch (PhotoTrans)
	{
	case EPhotoTrans::ZoomIn:
		{
			const float Duration = FMath::Max(PhotoZoomTime, KINDA_SMALL_NUMBER);
			const float A = FMath::Clamp(PhotoTransT / Duration, 0.f, 1.f);
			if (PivotCam && PhotoInitialOrthoWidth > 0.f)
			{
				const float Eased = A * A; // acelera hacia el final
				SetPhotoZoom(Pivot, FMath::Lerp(1.f, PhotoZoomOrthoFactor, Eased));
			}
			if (A >= 1.f)
			{
				CutToPhotoCamera();
			}
			break;
		}

	case EPhotoTrans::Settle:
		{
			const float Duration = FMath::Max(PhotoSettleTime, KINDA_SMALL_NUMBER);
			const float A = FMath::Clamp(PhotoTransT / Duration, 0.f, 1.f);
			if (PhotoCameraActor)
			{
				PhotoCameraActor->GetCameraComponent()->SetFieldOfView(
					FMath::InterpEaseOut(PhotoStartFOV, PhotoFOV, A, 2.f));
			}
			if (A >= 1.f)
			{
				PhotoTrans = EPhotoTrans::None;
			}
			break;
		}

	case EPhotoTrans::ZoomOut:
		{
			const float Duration = FMath::Max(PhotoZoomTime, KINDA_SMALL_NUMBER);
			const float A = FMath::Clamp(PhotoTransT / Duration, 0.f, 1.f);
			if (PivotCam && PhotoInitialOrthoWidth > 0.f)
			{
				SetPhotoZoom(Pivot, FMath::InterpEaseOut(PhotoZoomOrthoFactor, 1.f, A, 2.f));
			}
			if (A >= 1.f)
			{
				SetPhotoZoom(Pivot, 1.f);
				PhotoInitialOrthoWidth = 0.f;
				PhotoTrans = EPhotoTrans::None;
			}
			break;
		}

	default:
		break;
	}
}

void AClickMovePlayerController::ExitPhotoMode()
{
	if (!bPhotoMode)
	{
		return;
	}
	bPhotoMode = false;
	OnPhotoModeChanged.Broadcast(false);
	const bool bNeverCut = (PhotoTrans == EPhotoTrans::ZoomIn);

	if (!bNeverCut)
	{
		SetPhotoBackgroundHidden(false);
	}

	if (PhotoHUD)
	{
		PhotoHUD->RemoveFromParent();
		PhotoHUD = nullptr;
	}

	APawn* P = GetPawn();
	if (P)
	{
		P->SetActorHiddenInGame(false);
	}

	ARoomCameraPivot* Pivot = ActiveRoomPivot.Get();
	UCameraComponent* PivotCam = Pivot ? Pivot->GetCamera() : nullptr;

	if (bNeverCut)
	{
		// Soltó durante el zoom: seguimos en la vista del pivote, solo restauramos el zoom.
		SetPhotoZoom(Pivot, 1.f);
		PhotoInitialOrthoWidth = 0.f;
		PhotoTrans = EPhotoTrans::None;
	}
	else
	{
		if (Pivot)
		{
			SetViewTargetWithBlend(Pivot, 0.f);
			if (PivotCam && PhotoInitialOrthoWidth > 0.f && PhotoZoomTime > KINDA_SMALL_NUMBER)
			{
				// Arranca cerrado y se abre hasta el ancho normal.
				SetPhotoZoom(Pivot, PhotoZoomOrthoFactor);
				PhotoTransT = 0.f;
				PhotoTrans = EPhotoTrans::ZoomOut;
			}
			else
			{
				SetPhotoZoom(Pivot, 1.f);
				PhotoInitialOrthoWidth = 0.f;
				PhotoTrans = EPhotoTrans::None;
			}
		}
		else if (P)
		{
			SetViewTargetWithBlend(P, 0.f);
			PhotoInitialOrthoWidth = 0.f;
			PhotoTrans = EPhotoTrans::None;
		}

		if (PlayerCameraManager)
		{
			PlayerCameraManager->StartCameraFade(0.7f, 0.f, 0.2f, FLinearColor::Black, false, false);
		}
	}

	if (PhotoCameraActor)
	{
		PhotoCameraActor->Destroy();
		PhotoCameraActor = nullptr;
	}
	if (PhotoCaptureActor)
	{
		PhotoCaptureActor->Destroy();
		PhotoCaptureActor = nullptr;
	}

	bShowMouseCursor = true;
	SetInputMode(FInputModeGameOnly());
	ReleaseMouseCapture();
}


void AClickMovePlayerController::TickPhotoLook()
{
	if (!PhotoCameraActor)
	{
		return;
	}

	float DX = 0.f, DY = 0.f;
	GetInputMouseDelta(DX, DY);

	PhotoRot.Yaw += DX * PhotoLookSpeed;
	PhotoRot.Pitch = FMath::Clamp(PhotoRot.Pitch + DY * PhotoLookSpeed, PhotoMinPitch, PhotoMaxPitch);
	PhotoCameraActor->SetActorRotation(PhotoRot);
}

void AClickMovePlayerController::TakePhoto()
{
	if (!bPhotoMode || PhotoTrans == EPhotoTrans::ZoomIn || !PhotoCameraActor || !GetWorld())
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastPhotoTime < PhotoCooldown)
	{
		return;
	}
	LastPhotoTime = Now;

	// Qué hay en el centro del encuadre.
	const FVector Start = PhotoCameraActor->GetActorLocation();
	const FVector End = Start + PhotoRot.Vector() * PhotoTraceDistance;

	FCollisionQueryParams Query;
	Query.AddIgnoredActor(GetPawn());
	Query.AddIgnoredActor(PhotoCameraActor);

	FHitResult Hit;
	AActor* Subject = nullptr;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query))
	{
		Subject = Hit.GetActor();
	}
	if (UPhotoHUDWidget* HUD = Cast<UPhotoHUDWidget>(PhotoHUD))
	{
		HUD->PlayShotImage();
	}
	TryCaptureEvidence();
	// Flash + sonido.
	if (PlayerCameraManager)
	{
		PlayerCameraManager->StartCameraFade(0.9f, 0.f, 0.25f, FLinearColor::White, false, false);
	}
	if (PhotoShutterSound)
	{
		UGameplayStatics::PlaySound2D(this, PhotoShutterSound);
	}

	OnPhotoTaken.Broadcast(Subject);
}

void AClickMovePlayerController::OnRotateCameraLeft()
{
	if (bPhotoMode) return;
	UE_LOG(LogTemp, Warning, TEXT("OnRotateCameraLeft llamado"));
	RotateCameraStep(-CameraRotationStepDegrees);
}

void AClickMovePlayerController::OnRotateCameraRight()
{
	if (bPhotoMode) return;
	UE_LOG(LogTemp, Warning, TEXT("OnRotateCameraRight llamado"));
	RotateCameraStep(CameraRotationStepDegrees);
}

/** La foto de la víctima no se saca con la cámara: llega como dato y se convierte en una polaroid más. */
void AClickMovePlayerController::OnVictimDataDiscovered()
{
	UEvidenceSubsystem* Ev = GetGameInstance()->GetSubsystem<UEvidenceSubsystem>();
	const UVictimFileSubsystem* V = GetGameInstance()->GetSubsystem<UVictimFileSubsystem>();
	if (!Ev || !V || !V->HasPhoto() || VictimEvidenceId.IsNone() || Ev->IsCaptured(VictimEvidenceId))
	{
		return;
	}

	const int32 Slot = Ev->ResolveSlot(INDEX_NONE);
	if (UTextureRenderTarget2D* RT = Ev->GetOrCreateRenderTarget(Slot))
	{
		const FText Title = V->HasName() ? V->GetVictimName() : UnknownVictimTitle;
		ComposePolaroid(V->GetVictimPhoto(), RT, Title);
		Ev->CommitEvidence(VictimEvidenceId, Title, Slot);
	}
}

UEvidenceCaptionWidget* AClickMovePlayerController::GetCaption()
{
	if (!Caption)
	{
		Caption = CreateWidget<UEvidenceCaptionWidget>(this, UEvidenceCaptionWidget::StaticClass());
		if (Caption)
		{
			Caption->SetCaptionFont(PolaroidFont, 30);
			Caption->AddToViewport(50);
		}
	}
	return Caption;
}

void AClickMovePlayerController::RotateCameraStep(float DeltaYaw)
{
	if (IsFocused())
	{
		UE_LOG(LogTemp, Warning, TEXT("RotateCameraStep: IGNORADO, IsFocused=true"));
		return;
	}

	TargetCameraYaw = FMath::UnwindDegrees(TargetCameraYaw + DeltaYaw);
	UE_LOG(LogTemp, Warning, TEXT("RotateCameraStep: nuevo TargetCameraYaw=%f"), TargetCameraYaw);
}

// ------------------------------------------------------------------------
// Input handlers
// ------------------------------------------------------------------------
void AClickMovePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	TickExamineAnim(DeltaTime);
	TickFlashlight(DeltaTime);
	TickPhotoTransition(DeltaTime);

	if (ARoomCameraPivot* Pivot = ActiveRoomPivot.Get())
	{
		float MouseX = 0.f, MouseY = 0.f;
		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		const bool bMouse = SizeY > 0 && GetMousePosition(MouseX, MouseY);
		Pivot->TickPeek(bMouse ? MouseY / SizeY : 1.f,
			bMouse && !IsFocused() && !bPhotoMode && !bFadeBusy && PhotoTrans == EPhotoTrans::None, DeltaTime);
	}

	if (bPhotoMode)
	{
		if (!IsInputKeyDown(EKeys::RightMouseButton))
		{
			ExitPhotoMode();
		}
		else
		{
			if (PhotoTrans != EPhotoTrans::ZoomIn)
			{
				TickPhotoLook(); // no se mira hasta que ya estás en la cámara
			}
			return;
		}
	}

	if (!IsFocused())
	{
		if (!CachedCameraBoom.IsValid() && !ActiveRoomPivot.IsValid())
		{
			if (APawn* CamPawn = GetPawn())
			{
				CachedCameraBoom = CamPawn->FindComponentByClass<USpringArmComponent>();
			}
		}

		if (USpringArmComponent* Boom = CachedCameraBoom.Get())
		{
			FRotator CurrentRotation = Boom->GetRelativeRotation();
			const float DeltaToTarget = FMath::FindDeltaAngleDegrees(CurrentRotation.Yaw, TargetCameraYaw);
			const float NewYaw = CurrentRotation.Yaw + FMath::FInterpTo(0.f, DeltaToTarget, DeltaTime, CameraRotationInterpSpeed);
			Boom->SetRelativeRotation(FRotator(CurrentRotation.Pitch, NewYaw, CurrentRotation.Roll));
		}
	}

	if (!PendingPickableActor.IsValid() || !PendingPickableComponent.IsValid())
	{
		return;
	}

	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		ClearPendingPickable();
		return;
	}

	if (bFacingPending)
	{
		TickFacingPending(DeltaTime);
		return;
	}

	// Si no responde en un rato (quedó trabado), cancelamos.
	PendingApproachElapsed += DeltaTime;
	if (bHasApproachLocation && PendingApproachElapsed > ApproachTimeout)
	{
		UE_LOG(LogTemp, Warning, TEXT(">>> CANCELADO por timeout"));
		StopMovement();
		ClearPendingPickable();
		return;
	}

	const FVector Goal = bHasApproachLocation
		? PendingApproachLocation
		: PendingPickableActor->GetActorLocation();
	const float Radius = bHasApproachLocation
		? FMath::Max(PendingPickableComponent->ApproachAcceptanceRadius, MinApproachRadius)
		: PickableApproachAcceptanceRadius;

	const float DistSq = FVector::DistSquared2D(ControlledPawn->GetActorLocation(), Goal);
	bool bArrived = DistSq <= FMath::Square(Radius);

	// Si el personaje se detuvo (path terminado o bloqueado), decidimos ahora.
	if (bHasApproachLocation && !bArrived && PendingApproachElapsed > 0.4f)
	{
		if (ControlledPawn->GetVelocity().SizeSquared2D() < 25.f)
		{
			ApproachStoppedTime += DeltaTime;
		}
		else
		{
			ApproachStoppedTime = 0.f;
		}

		if (ApproachStoppedTime > 0.3f)
		{
			if (DistSq <= FMath::Square(GetFallbackApproachRadius(*ControlledPawn, *PendingPickableComponent)))
			{
				UE_LOG(LogTemp, Warning, TEXT(">>> Frenó cerca (Dist=%f), se da por llegado"), FMath::Sqrt(DistSq));
				bArrived = true;
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT(">>> CANCELADO frenó lejos Dist=%f Radius=%f"),
					FMath::Sqrt(DistSq), Radius);
				StopMovement();
				ClearPendingPickable();
				return;
			}
		}
	}

	if (bArrived)
	{
		AActor* TargetActor = PendingPickableActor.Get();
		UPickableComponent* TargetPickable = PendingPickableComponent.Get();
		UE_LOG(LogTemp, Warning, TEXT(">>> LLEGÓ Target=%s Pickable=%s"),
			*GetNameSafe(TargetActor), *GetNameSafe(TargetPickable));

		const bool bFace = bHasApproachLocation && TargetPickable && TargetPickable->bFaceObjectOnArrival;
		StopMovement();

		if (bFace && TargetActor)
		{
			StartFacingPending(); // interactúa cuando termina de girar
			return;
		}
		ClearPendingPickable();

		if (TargetActor && TargetPickable && TargetPickable->bIsPickable)
		{
			HandlePickableInteraction(TargetActor, TargetPickable);
		}
	}
}

void AClickMovePlayerController::StartFacingPending()
{
	const APawn* ControlledPawn = GetPawn();
	const AActor* Target = PendingPickableActor.Get();
	if (!ControlledPawn || !Target)
	{
		ClearPendingPickable();
		return;
	}

	const FVector ToTarget = Target->GetActorLocation() - ControlledPawn->GetActorLocation();
	FaceStartYaw = ControlledPawn->GetActorRotation().Yaw;
	const float Angle = FMath::Abs(FMath::FindDeltaAngleDegrees(FaceStartYaw, static_cast<float>(ToTarget.Rotation().Yaw)));

	// Ya lo está mirando: no lo hacemos esperar.
	FaceDuration = Angle < 3.f ? 0.f : FMath::Clamp(Angle / FaceTurnSpeed, FaceMinTime, FMath::Max(FaceMinTime, FaceMaxTime));
	FaceElapsed = 0.f;
	bFacingPending = true;
}

void AClickMovePlayerController::TickFacingPending(float DeltaTime)
{
	APawn* ControlledPawn = GetPawn();
	AActor* Target = PendingPickableActor.Get();
	UPickableComponent* Pickable = PendingPickableComponent.Get();

	FaceElapsed += DeltaTime;
	const float Alpha = FaceDuration > 0.f ? FMath::Clamp(FaceElapsed / FaceDuration, 0.f, 1.f) : 1.f;

	// El destino se recalcula: el personaje todavía puede estar terminando de frenar.
	const float TargetYaw = (Target->GetActorLocation() - ControlledPawn->GetActorLocation()).Rotation().Yaw;
	const float Yaw = FaceStartYaw + FMath::FindDeltaAngleDegrees(FaceStartYaw, TargetYaw) * FMath::SmoothStep(0.f, 1.f, Alpha);
	ControlledPawn->SetActorRotation(FRotator(0.f, Yaw, 0.f));

	if (Alpha >= 1.f)
	{
		ClearPendingPickable();
		if (Pickable->bIsPickable)
		{
			HandlePickableInteraction(Target, Pickable);
		}
	}
}

void AClickMovePlayerController::ClearPendingPickable()
{
	bFacingPending = false;
	PendingPickableActor = nullptr;
	PendingPickableComponent = nullptr;
	bHasApproachLocation = false;
}

void AClickMovePlayerController::OnInputStarted()
{
	// Cada click empieza de cero, aunque el anterior se haya soltado con una interfaz abierta.
	bMoveClick = false;
	FollowTime = 0.f;

	if (bFadeBusy) return;
	if (bPhotoMode) return;
	const EInteractionMode Mode = GetCurrentMode();

	if (Mode == EInteractionMode::Examine)
	{
		return;
	}

	// En el tablero el click agarra fotos.
	if (ActiveBoard)
	{
		ActiveBoard->PressCursor();
		return;
	}

	ClearPendingPickable();

	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_Visibility, true, Hit) && Hit.GetActor())
	{
		if (UPickableComponent* Pickable = Hit.GetActor()->FindComponentByClass<UPickableComponent>())
		{
			if (CanInteractWithPickable(Pickable))
			{
				InteractOrApproach(Hit.GetActor(), Pickable);
				return;
			}
		}
	}

	if (!IsFocused())
	{
		StopMovement();
		bMoveClick = GetFloorLocationUnderCursor(CachedDestination);
	}
}

bool AClickMovePlayerController::CanInteractWithPickable(const UPickableComponent* Pickable) const
{
	if (!Pickable || !Pickable->bIsPickable)
	{
		return false;
	}

	const EInteractionMode CurrentMode = GetCurrentMode();
	const bool bRequiresSubScene = Pickable->Mode == EInteractionMode::Examine || Pickable->bOnlyInsideSubScene;

	if (bRequiresSubScene)
	{
		return CurrentMode == EInteractionMode::EnterSubScene;
	}

	return CurrentMode == EInteractionMode::None;
}

void AClickMovePlayerController::OnSetDestinationTriggered()
{
	if (bFadeBusy) return;
	if (bPhotoMode) return;
	if (IsFocused() || !bMoveClick)
	{
		return;
	}

	FollowTime += GetWorld()->GetDeltaSeconds();

	FVector FloorLocation;
	if (!GetFloorLocationUnderCursor(FloorLocation))
	{
		return;
	}
	if (PendingPickableActor.IsValid()) return;

	CachedDestination = FloorLocation;

	if (APawn* ControlledPawn = GetPawn())
	{
		const FVector WorldDirection = (CachedDestination - ControlledPawn->GetActorLocation()).GetSafeNormal2D();
		ControlledPawn->AddMovementInput(WorldDirection, 1.0, false);
	}
}

void AClickMovePlayerController::OnSetDestinationReleased()
{
	if (ActiveBoard)
	{
		ActiveBoard->ReleaseCursor();
	}

	// Si el click disparó una interacción, no mandamos al personaje a caminar además.
	const bool bWasMoveClick = bMoveClick;
	bMoveClick = false;
	if (!bWasMoveClick || bPhotoMode || bFadeBusy || IsFocused() || PendingPickableActor.IsValid())
	{
		return;
	}
	// Click corto: navega al punto por NavMesh. Click sostenido/arrastrado:
	// ya nos movimos frame a frame en OnSetDestinationTriggered, no hace falta más.
	if (FollowTime <= ShortPressThreshold)
	{
		UAIBlueprintHelperLibrary::SimpleMoveToLocation(this, CachedDestination);
		ShowClickMarker(CachedDestination);
	}
}

void AClickMovePlayerController::ShowClickMarker(const FVector& Destination)
{
	const APawn* ControlledPawn = GetPawn();
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!bShowClickMarker || !ControlledPawn || !Nav)
	{
		return;
	}

	// Mismo ajuste que hace el movimiento: si el punto no es caminable, no hay nada que marcar.
	FNavLocation Nearest;
	if (!Nav->ProjectPointToNavigation(Destination, Nearest))
	{
		return;
	}

	// Altura real del piso ahí (por ejemplo, arriba de la alfombra).
	FVector FloorPoint(Nearest.Location.X, Nearest.Location.Y, ControlledPawn->GetNavAgentLocation().Z);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ClickMarker), true, ControlledPawn);
	if (GetWorld()->LineTraceSingleByChannel(Hit, FloorPoint + FVector(0.f, 0.f, 50.f), FloorPoint - FVector(0.f, 0.f, 100.f), ECC_Visibility, Params))
	{
		FloorPoint.Z = Hit.ImpactPoint.Z;
	}

	if (!ClickMarker)
	{
		ClickMarker = GetWorld()->SpawnActor<AClickMarker>();
	}
	if (ClickMarker)
	{
		ClickMarker->Show(FloorPoint, ClickMarkerColor, ClickMarkerSize, ClickMarkerTime);
	}
}

void AClickMovePlayerController::OnClickPressed()
{
	// En modo Examine el click no hace trace normal: arrastrar (ClickHoldAction)
	// es lo que rota el objeto. Un click "suelto" acá no hace nada.
	if (GetCurrentMode() == EInteractionMode::Examine)
	{
		return;
	}

	FHitResult Hit;
	if (!GetHitResultUnderCursor(ECC_Visibility, false, Hit) || !Hit.GetActor())
	{
		return;
	}

	if (UPickableComponent* Pickable = Hit.GetActor()->FindComponentByClass<UPickableComponent>())
	{
		if (Pickable->bIsPickable)
		{
			HandlePickableInteraction(Hit.GetActor(), Pickable);

			// Si este mismo click nos metió en modo Examine, arrancamos el
			// arrastre ya mismo (el botón sigue presionado en este frame).
			if (GetCurrentMode() == EInteractionMode::Examine)
			{
				bIsDraggingExamine = true;
				UE_LOG(LogTemp, Warning, TEXT("Entered Examine + forced dragging=true"));
			}
			return;
		}
	}

	// No es pickeable: solo movemos al personaje en el nivel top-down (stack vacío).
	// Dentro de una sub-escena, clickear algo que no es pickeable no hace nada.
	if (!IsFocused())
	{
		UAIBlueprintHelperLibrary::SimpleMoveToLocation(this, Hit.Location);
	}
}

void AClickMovePlayerController::OnClickHoldStarted()
{
	UE_LOG(LogTemp, Warning, TEXT("ClickHold Started, mode=%d"), (int32)GetCurrentMode());
	if (GetCurrentMode() == EInteractionMode::Examine)
	{
		bIsDraggingExamine = true;
	}
}

void AClickMovePlayerController::OnClickHoldReleased()
{
	bIsDraggingExamine = false;
}

void AClickMovePlayerController::OnLook(const FInputActionValue& Value)
{
	const FVector2D Delta = Value.Get<FVector2D>();
	const EInteractionMode Mode = GetCurrentMode();

	if (Mode == EInteractionMode::Examine && IsInputKeyDown(EKeys::LeftMouseButton))
	{
		if (ExamineAnim.bActive && !ExamineAnim.bReturning)
		{
			return;
		}
		AActor* Target = FocusStack.Last().ExamineTarget;
		if (!Target)
		{
			return;
		}

		const UPickableComponent* Pickable = Target->FindComponentByClass<UPickableComponent>();
		const float Speed = Pickable ? Pickable->ExamineRotationSpeed : 0.5f;

		ASubSceneFirstPersonPawn* FPPawn = Cast<ASubSceneFirstPersonPawn>(GetPawn());
		if (!FPPawn)
		{
			return;
		}

		const FQuat CameraQuat = FPPawn->GetCameraRotation().Quaternion();
		const FVector CameraRight = CameraQuat.GetRightVector();
		const FVector CameraUp = CameraQuat.GetUpVector();

		const FQuat YawDelta = FQuat(CameraUp, FMath::DegreesToRadians(Delta.X * Speed));
		const FQuat PitchDelta = FQuat(CameraRight, FMath::DegreesToRadians(-Delta.Y * Speed));

		const FQuat CurrentQuat = Target->GetActorQuat();
		const FQuat NewQuat = YawDelta * PitchDelta * CurrentQuat;
		Target->SetActorRotation(NewQuat);
	}
	else if (Mode == EInteractionMode::EnterSubScene && !bFadeBusy && IsInputKeyDown(EKeys::RightMouseButton))
	{
		// Solo con el click derecho apretado. No alcanza con que llegue movimiento:
		// si el mouse quedó capturado, llega aunque no se apriete nada.
		if (ASubSceneFirstPersonPawn* FPPawn = Cast<ASubSceneFirstPersonPawn>(GetPawn()))
		{
			FPPawn->AddLookInput(Delta);
		}
	}
}

void AClickMovePlayerController::OnCancel()
{
	if (bPhotoMode || bFadeBusy) return;

	const EInteractionMode Mode = GetCurrentMode();
	const bool bClosesCamera = FocusStack.Num() > 0 && FocusStack.Last().bLinkedToPrevious;
	const int32 CameraIndex = FocusStack.Num() - (bClosesCamera ? 2 : 1);
	const bool bGlidesBack = FocusStack.IsValidIndex(CameraIndex) && FocusStack[CameraIndex].bGlideCamera;
	if (!bGlidesBack
		&& (Mode == EInteractionMode::FirstPersonView || Mode == EInteractionMode::EnterSubScene || bClosesCamera))
	{
		RunWithFade([this]() { PopFocus(); });
	}
	else
	{
		PopFocus(); // UI y Examine siguen siendo instantáneos
	}
}

void AClickMovePlayerController::ApplyPersistentMouseCapture()
{
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		Viewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently);
		Viewport->SetMouseLockMode(EMouseLockMode::LockAlways);

		UE_LOG(LogTemp, Warning, TEXT("MouseCapture set. Current CaptureMode=%d LockMode=%d"),
			(int32)Viewport->GetMouseCaptureMode(), (int32)Viewport->GetMouseLockMode());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ApplyPersistentMouseCapture: no GameViewport found!"));
	}
}

void AClickMovePlayerController::ReleaseMouseCapture()
{
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		Viewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringMouseDown);
		Viewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
	}

	// SetInputMode(GameOnly) ya pidió capturar el mouse: cambiar el modo no lo suelta.
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		LocalPlayer->GetSlateOperations().ReleaseMouseCapture().ReleaseMouseLock();
	}
}

// ------------------------------------------------------------------------
// Interacción con pickeables
// ------------------------------------------------------------------------

void AClickMovePlayerController::HandlePickableInteraction(AActor* Target, UPickableComponent* Pickable)
{
	UE_LOG(LogTemp, Warning, TEXT(">>> HandlePickable Target=%s FadeBusy=%d Mode=%d"),
		*GetNameSafe(Target), (int32)bFadeBusy, Pickable ? (int32)Pickable->Mode : -1);

	if (bFadeBusy) return;

	GrantVictimData(Pickable);

	switch (Pickable->Mode)
	{
	case EInteractionMode::ShowUI:
		{
			TSubclassOf<UUserWidget> WClass = Pickable->WidgetClass;
			TWeakObjectPtr<ACameraActor> FocusCam = Pickable->WidgetFocusCamera;
			const float Delay = Pickable->WidgetDelayAfterCamera;

			if (FocusCam.IsValid())
			{
				// Con cámara: la cámara llega, se posa, y luego aparece el widget.
				TWeakObjectPtr<AActor> Source = Target;
				// En una sub-escena la cámara viaja. Desde la habitación (cámara ortográfica) va con fundido.
				const bool bGlide = GetCurrentMode() == EInteractionMode::EnterSubScene;

				auto Open = [this, WClass, FocusCam, Delay, Source, bGlide]()
				{
					PushFirstPersonCamera(FocusCam.Get(), bGlide);

					GetWorldTimerManager().SetTimer(FocusWidgetTimer,
						FTimerDelegate::CreateWeakLambda(this, [this, WClass, Source]()
						{
							// Si el jugador cerró la cámara mientras tanto, no abrimos nada.
							if (GetCurrentMode() == EInteractionMode::FirstPersonView)
							{
								PushShowUI(WClass, true, Source.Get());
							}
						}),
						FMath::Max(Delay + (bGlide ? CameraGlideTime : 0.f), 0.02f), false);
				};

				if (bGlide)
				{
					Open();
				}
				else
				{
					RunWithFade(Open);
				}
			}
			else
			{
				PushShowUI(WClass); // sin cámara: como siempre
			}
			break;
		}

	case EInteractionMode::FirstPersonView:
	{
		TWeakObjectPtr<ACameraActor> Cam = Pickable->FocusCamera;
		RunWithFade([this, Cam]() { PushFirstPersonCamera(Cam.Get()); });
		break;
	}

	case EInteractionMode::EnterSubScene:
	{
		TSubclassOf<APawn> PawnClass = Pickable->SubScenePawnClass;
		TWeakObjectPtr<AActor> Entry = Pickable->SubSceneEntryPoint;
		if (AEvidenceBoard* Board = Cast<AEvidenceBoard>(Target))
		{
			TWeakObjectPtr<AEvidenceBoard> WeakBoard = Board;
			RunWithFade([this, WeakBoard]()
			{
				if (WeakBoard.IsValid()) PushEvidenceBoard(WeakBoard.Get());
			});
			break;
		}
		RunWithFade([this, PawnClass, Entry]() { PushSubScene(PawnClass, Entry.Get()); });
		break;
	}

	case EInteractionMode::Examine:
		PushExamine(Target);
		break;

	case EInteractionMode::SimpleEvent:
		Pickable->OnInteractEvent.Broadcast();
		break;

	default:
		break;
	}
}

bool AClickMovePlayerController::GetFloorLocationUnderCursor(FVector& OutLocation) const
{
	FVector WorldOrigin, WorldDirection;
	if (!DeprojectMousePositionToWorld(WorldOrigin, WorldDirection))
	{
		return false;
	}

	// Usamos la altura de los pies del pawn como referencia del plano del piso: con la del
	// centro, la cámara inclinada corre el destino respecto de donde se clickeó.
	// Sirve mientras el piso sea plano (sin escalones/rampas); si tu escena
	// tiene desniveles, este approach necesitaría ajustarse por zona.
	const APawn* ControlledPawn = GetPawn();
	const float FloorZ = ControlledPawn ? ControlledPawn->GetNavAgentLocation().Z : 0.f;

	const FPlane FloorPlane(FVector(0.f, 0.f, FloorZ), FVector::UpVector);
	OutLocation = FMath::RayPlaneIntersection(WorldOrigin, WorldDirection, FloorPlane);
	return true;
}

// ------------------------------------------------------------------------
// Stack de foco
// ------------------------------------------------------------------------

void AClickMovePlayerController::PushShowUI(TSubclassOf<UUserWidget> WidgetClass, bool bLinkedToPrevious, AActor* Source)
{
	if (!WidgetClass)
	{
		return;
	}

	FFocusLayer Layer;
	Layer.Mode = EInteractionMode::ShowUI;
	Layer.bLinkedToPrevious = bLinkedToPrevious;

	Layer.PreviousPawn = GetPawn();
	Layer.Widget = CreateWidget<UUserWidget>(this, WidgetClass);

	if (!Layer.Widget)
	{
		return; // sin interfaz no hay nada que cerrar: no apilamos una capa vacía
	}
	{
		// El teléfono se dibuja pegado al modelo 3D que se clickeó. Va antes de AddToViewport:
		// mover widgets ya visibles descarta su parte Slate y dejan de actualizarse.
		if (UTelefonoWidget* PhoneWidget = Cast<UTelefonoWidget>(Layer.Widget))
		{
			PhoneWidget->AttachToPhone(Source);
		}

		Layer.Widget->AddToViewport();
		FocusInputOnWidget(Layer.Widget);
	}

	FocusStack.Add(Layer);
}

void AClickMovePlayerController::FocusInputOnWidget(UUserWidget* Widget)
{
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Widget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
}

void AClickMovePlayerController::PushFirstPersonCamera(ACameraActor* Camera, bool bGlide)
{
	if (!Camera)
	{
		return;
	}

	FFocusLayer Layer;
	Layer.Mode = EInteractionMode::FirstPersonView;
	Layer.PreviousPawn = GetPawn();
	Layer.PreviousViewTarget = GetViewTarget();

	Layer.bGlideCamera = bGlide;

	if (bGlide)
	{
		GlideViewTo(Camera);
	}
	else
	{
		SetViewTargetWithBlend(Camera, 0.5f, EViewTargetBlendFunction::VTBlend_EaseInOut);
	}
	SetPhotoBackgroundHidden(true);
	FocusStack.Add(Layer);
}

void AClickMovePlayerController::PushSubScene(TSubclassOf<APawn> PawnClass, AActor* EntryPoint)
{
	UE_LOG(LogTemp, Warning, TEXT(">>> PushSubScene Pawn=%s Entry=%s"),
	*GetNameSafe(PawnClass), *GetNameSafe(EntryPoint));
	if (EntryPoint)
	{
		PushSubSceneAt(PawnClass, EntryPoint->GetActorTransform());
	}
}

void AClickMovePlayerController::PushEvidenceBoard(AEvidenceBoard* Board)
{
	if (!PushSubSceneAt(ASubSceneFirstPersonPawn::StaticClass(), Board->GetViewTransform()))
	{
		return;
	}
	if (ASubSceneFirstPersonPawn* View = Cast<ASubSceneFirstPersonPawn>(GetPawn()))
	{
		View->SetLookRange(18.f, 12.f); // el tablero no se pierde de vista
	}
	ActiveBoard = Board;
	Board->BeginUse(this, GetCaption());
}

bool AClickMovePlayerController::PushSubSceneAt(TSubclassOf<APawn> PawnClass, const FTransform& Entry)
{
	if (!PawnClass || !GetWorld())
	{
		return false;
	}

	FFocusLayer Layer;
	Layer.Mode = EInteractionMode::EnterSubScene;
	Layer.PreviousPawn = GetPawn();
	Layer.PreviousViewTarget = GetViewTarget();

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	APawn* NewPawn = GetWorld()->SpawnActor<APawn>(
		PawnClass, Entry.GetLocation(), Entry.Rotator(), SpawnParams);

	if (!NewPawn)
	{
		return false;
	}

	Layer.SpawnedPawn = NewPawn;
	OnSubSceneStateChanged.Broadcast(true); // recién acá: si algo falló antes, no entramos

	// Antes de apagarle la colisión al personaje: si todavía lo controla el jugador, los
	// triggers de habitación creen que salió caminando y pueden cambiar la cámara.
	Possess(NewPawn);

	// Escondemos el pawn de top-down en vez de destruirlo: conserva posición y estado
	// para cuando volvamos con PopFocus().
	if (APawn* PawnToHide = Layer.PreviousPawn)
	{
		PawnToHide->SetActorHiddenInGame(true);
		PawnToHide->SetActorEnableCollision(false);
		PawnToHide->SetActorTickEnabled(false);
	}

	SetViewTargetWithBlend(NewPawn, 0.5f, EViewTargetBlendFunction::VTBlend_EaseInOut);
	SetPhotoBackgroundHidden(true);
	FocusStack.Add(Layer);
	return true;
}

void AClickMovePlayerController::PushExamine(AActor* TargetActor)
{
	if (!TargetActor)
	{
		return;
	}

	FFocusLayer Layer;
	Layer.Mode = EInteractionMode::Examine;
	Layer.ExamineTarget = TargetActor;
	Layer.ExamineOriginalLocation = TargetActor->GetActorLocation();
	Layer.ExamineOriginalRotation = TargetActor->GetActorRotation();

	// Evita que colisione con nada mientras viaja y flota frente a la cámara.
	TargetActor->SetActorEnableCollision(false);

	// Destino: delante de donde la cámara está mirando ahora, sin mover la vista.
	if (ASubSceneFirstPersonPawn* FPPawn = Cast<ASubSceneFirstPersonPawn>(GetPawn()))
	{
		const UPickableComponent* Pickable = TargetActor->FindComponentByClass<UPickableComponent>();
		const float Distance = Pickable ? Pickable->ExamineDistance : 150.f;

		const FVector EndLoc = FPPawn->GetCameraLocation() + FPPawn->GetCameraRotation().Vector() * Distance;
		StartExamineAnim(TargetActor, EndLoc, FPPawn->GetCameraRotation().Quaternion(), false);
		StartFlashlight(FPPawn->GetCameraLocation(), FPPawn->GetCameraRotation(), EndLoc);
	}

	FocusStack.Add(Layer);
}

void AClickMovePlayerController::StartExamineAnim(AActor* Actor, const FVector& EndLoc, const FQuat& EndQuat, bool bReturning)
{
	if (!Actor)
	{
		return;
	}

	// Si había otra animación (de otro objeto), la dejamos terminada.
	if (ExamineAnim.bActive && ExamineAnim.Actor.Get() != Actor)
	{
		FinishExamineAnim();
	}

	ExamineAnim.Actor = Actor;
	ExamineAnim.StartLoc = Actor->GetActorLocation(); // arranca desde donde esté ahora
	ExamineAnim.StartQuat = Actor->GetActorQuat();
	ExamineAnim.EndLoc = EndLoc;
	ExamineAnim.EndQuat = EndQuat;
	ExamineAnim.T = 0.f;
	ExamineAnim.bReturning = bReturning;
	ExamineAnim.bActive = true;
}

void AClickMovePlayerController::FinishExamineAnim()
{
	if (!ExamineAnim.bActive)
	{
		return;
	}

	if (AActor* A = ExamineAnim.Actor.Get())
	{
		A->SetActorLocationAndRotation(ExamineAnim.EndLoc, ExamineAnim.EndQuat);
		if (ExamineAnim.bReturning)
		{
			A->SetActorEnableCollision(true);
		}
	}
	ExamineAnim.bActive = false;
}

void AClickMovePlayerController::TickExamineAnim(float DeltaTime)
{
	if (!ExamineAnim.bActive)
	{
		return;
	}

	AActor* A = ExamineAnim.Actor.Get();
	if (!A)
	{
		ExamineAnim.bActive = false;
		return;
	}

	ExamineAnim.T += DeltaTime / FMath::Max(ExamineMoveTime, KINDA_SMALL_NUMBER);
	const float Alpha = FMath::Clamp(ExamineAnim.T, 0.f, 1.f);
	const float E = FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f);

	FVector Loc = FMath::Lerp(ExamineAnim.StartLoc, ExamineAnim.EndLoc, E);
	Loc.Z += FMath::Sin(PI * E) * ExamineArcHeight;

	A->SetActorLocationAndRotation(Loc, FQuat::Slerp(ExamineAnim.StartQuat, ExamineAnim.EndQuat, E));

	if (Alpha >= 1.f)
	{
		FinishExamineAnim();
	}
}

void AClickMovePlayerController::PopFocus()
{
	if (FocusStack.Num() == 0)
	{
		return;
	}

	const FFocusLayer Layer = FocusStack.Pop();

	switch (Layer.Mode)
	{
	case EInteractionMode::ShowUI:
		if (UTelefonoWidget* PhoneWidget = Cast<UTelefonoWidget>(Layer.Widget))
		{
			PhoneWidget->Dismiss(); // se desvanece mientras la cámara se aleja
		}
		else if (Layer.Widget)
		{
			Layer.Widget->RemoveFromParent();
		}
		bShowMouseCursor = true;
		SetInputMode(FInputModeGameOnly());
		ReleaseMouseCapture();

		if (Layer.bLinkedToPrevious)
		{
			PopFocus(); // cierra la capa de cámara que la precede
		}
		else if (FocusStack.Num() > 0 && FocusStack.Last().Mode == EInteractionMode::ShowUI && FocusStack.Last().Widget)
		{
			FocusInputOnWidget(FocusStack.Last().Widget); // abajo quedó otra interfaz (ej: el teléfono)
		}
		break;

	case EInteractionMode::FirstPersonView:
		// Si la interfaz todavía no había aparecido, que no aparezca en la próxima entrada.
		GetWorldTimerManager().ClearTimer(FocusWidgetTimer);

		// Volvemos a mirar desde donde estábamos (sub-escena o cámara de la habitación).
		if (AActor* BackTo = IsValid(Layer.PreviousViewTarget) ? Layer.PreviousViewTarget.Get() : Cast<AActor>(GetPawn()))
		{
			if (Layer.bGlideCamera)
			{
				GlideViewTo(BackTo);
			}
			else
			{
				SetViewTargetWithBlend(BackTo, 0.f);
			}
		}
		SetPhotoBackgroundHidden(false);
		break;

	case EInteractionMode::EnterSubScene:
		if (ActiveBoard)
		{
			ActiveBoard->EndUse();
			ActiveBoard = nullptr;
		}
		OnSubSceneStateChanged.Broadcast(false);

		if (Layer.PreviousPawn)
		{
			Layer.PreviousPawn->SetActorHiddenInGame(false);
			Layer.PreviousPawn->SetActorEnableCollision(true);
			Layer.PreviousPawn->SetActorTickEnabled(true);

			// Evita que Possess mande la vista a la cámara del personaje por un instante.
			const bool bPrevAuto = bAutoManageActiveCameraTarget;
			bAutoManageActiveCameraTarget = false;
			Possess(Layer.PreviousPawn);
			bAutoManageActiveCameraTarget = bPrevAuto;

			// El pivote se prepara ANTES de mirar a través de él.
			if (ARoomCameraPivot* Pivot = ActiveRoomPivot.Get())
			{
				Pivot->SetRoomVisible(true);
				SetViewTargetWithBlend(Pivot, 0.f); // corte directo, sin blend ortho/perspectiva
			}
			else
			{
				SetViewTargetWithBlend(Layer.PreviousPawn, 0.f);
			}
		}

		// Recién ahora, con la cámara ya en el pivote, volvemos el fondo.
		SetPhotoBackgroundHidden(false);

		if (Layer.SpawnedPawn)
		{
			Layer.SpawnedPawn->Destroy();
		}
		bShowMouseCursor = true;
		SetInputMode(FInputModeGameOnly());
		ReleaseMouseCapture();
		break;

	case EInteractionMode::Examine:
		if (Layer.ExamineTarget)
		{
			StopFlashlight();
			// Vuelve volando a su lugar; la colisión se reactiva al llegar.
			StartExamineAnim(Layer.ExamineTarget, Layer.ExamineOriginalLocation,
				Layer.ExamineOriginalRotation.Quaternion(), true);
		}
		break;

	default:
		break;
	}
}

EInteractionMode AClickMovePlayerController::GetCurrentMode() const
{
	return FocusStack.Num() > 0 ? FocusStack.Last().Mode : EInteractionMode::None;
}

void AClickMovePlayerController::OnEvidenceCaptured(FName EvidenceId, int32 SlotIndex)
{
	if (UEvidenceCaptionWidget* Line = GetCaption())
	{
		Line->ShowMessage(NewEvidenceText, 3.5f);
	}
}

bool AClickMovePlayerController::TryCaptureEvidence()
{
	UWorld* World = GetWorld();
	UEvidenceSubsystem* Ev = GetGameInstance() ? GetGameInstance()->GetSubsystem<UEvidenceSubsystem>() : nullptr;
	if (!World || !Ev || !PhotoCameraActor)
	{
		return false;
	}

	const FVector CamLoc = PhotoCameraActor->GetActorLocation();
	const FVector CamFwd = PhotoRot.Vector();

	// 1) Evidencia pedida, dentro del cono, visible y sin nada tapándola. Gana la más centrada.
	UEvidenceComponent* Best = nullptr;
	float BestAngle = TNumericLimits<float>::Max();

	for (TObjectIterator<UEvidenceComponent> It; It; ++It)
	{
		UEvidenceComponent* C = *It;
		AActor* EvOwner = IsValid(C) ? C->GetOwner() : nullptr;
		if (!EvOwner || C->GetWorld() != World || EvOwner->IsHidden()) continue;
		if (!Ev->CanCapture(C->EvidenceId)) continue;

		FBox Box = EvOwner->GetComponentsBoundingBox();
		const FVector Target = Box.IsValid ? Box.GetCenter() : EvOwner->GetActorLocation();

		const FVector ToTarget = Target - CamLoc;
		const float Dist = ToTarget.Size();
		if (Dist < KINDA_SMALL_NUMBER || Dist > C->MaxDistance) continue;

		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(CamFwd, ToTarget / Dist)));
		if (Angle > C->MaxAngle || Angle >= BestAngle) continue;

		FCollisionQueryParams Query;
		Query.AddIgnoredActor(GetPawn());
		Query.AddIgnoredActor(PhotoCameraActor);
		Query.AddIgnoredActor(EvOwner);

		// Alcanza con ver una parte: el centro puede estar tapado por algo apoyado encima.
		const FVector Extent = Box.IsValid ? Box.GetExtent() * 0.7f : FVector::ZeroVector;
		const FVector Side = FVector::CrossProduct(FVector::UpVector, ToTarget).GetSafeNormal();
		const float Half = FMath::Abs(Side.X) * Extent.X + FMath::Abs(Side.Y) * Extent.Y;
		const FVector Near = -ToTarget.GetSafeNormal2D() * FMath::Min(Extent.X, Extent.Y);
		const FVector Points[] = { Target, Target + Near, Target + Side * Half, Target - Side * Half,
			Target + FVector(0.f, 0.f, Extent.Z) };

		// Un choque pegado al objeto no lo tapa: la colisión de una pared puede ser más gruesa
		// que la pared y envolver lo que cuelga de ella (el reloj).
		const FBox Around = Box.IsValid ? Box.ExpandBy(25.f) : FBox(Target - FVector(25.f), Target + FVector(25.f));

		bool bVisible = false;
		for (const FVector& Point : Points)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, CamLoc, Point, ECC_Visibility, Query)
				|| Around.IsInsideOrOn(Hit.ImpactPoint))
			{
				bVisible = true;
				break;
			}
		}
		if (!bVisible)
		{
			continue; // hay algo en el medio
		}

		Best = C;
		BestAngle = Angle;
	}

	if (!Best)
	{
		return false;
	}

	const int32 Slot = Ev->ResolveSlot(Best->SlotIndex);
	UTextureRenderTarget2D* RT = (Slot != INDEX_NONE) ? Ev->GetOrCreateRenderTarget(Slot) : nullptr;
	if (!RT)
	{
		return false;
	}

	// 2) Cámara de captura (se crea una vez por sesión de foto).
	if (!PhotoCaptureActor)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		PhotoCaptureActor = World->SpawnActor<ASceneCapture2D>(CamLoc, PhotoRot, Params);
		if (!PhotoCaptureActor) return false;

		USceneCaptureComponent2D* Setup = PhotoCaptureActor->GetCaptureComponent2D();
		Setup->bCaptureEveryFrame = false;
		Setup->bCaptureOnMovement = false;
		Setup->bAlwaysPersistRenderingState = true;
		Setup->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	}

	// La textura es cuadrada: usamos el FOV vertical de la cámara del jugador
	// para que la foto muestre el mismo alto que se ve en pantalla.
	int32 VX = 0, VY = 0;
	GetViewportSize(VX, VY);
	const float Aspect = (VY > 0) ? static_cast<float>(VX) / VY : 16.f / 9.f;
	const float VFov = FMath::RadiansToDegrees(
		2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(PhotoFOV) * 0.5f) / Aspect));

	PhotoCaptureActor->SetActorLocationAndRotation(CamLoc, PhotoRot);

	USceneCaptureComponent2D* Cap = PhotoCaptureActor->GetCaptureComponent2D();
	UTextureRenderTarget2D* TempRT = Ev->GetCaptureRenderTarget();
	Cap->TextureTarget = TempRT;
	Cap->FOVAngle = VFov;

	// La escena es muy oscura: la foto se expone más que la pantalla para que el objeto se reconozca.
	Cap->PostProcessSettings.bOverride_AutoExposureBias = true;
	Cap->PostProcessSettings.AutoExposureBias = PhotoExposure;

	Cap->CaptureScene();

	// Marco polaroid sobre la textura final de la casilla.
	ComposePolaroid(TempRT, RT, Best->Title);
	// 3) Guardar.
	Ev->CommitEvidence(Best->EvidenceId, Best->Title, Slot);
	return true;

}

void AClickMovePlayerController::ComposePolaroid(UTexture* Photo, UTextureRenderTarget2D* Target, const FText& Title)
{
	if (!Photo || !Target)
	{
		return;
	}

	// Fondo crema (el "papel" del polaroid).
	UKismetRenderingLibrary::ClearRenderTarget2D(this, Target, FLinearColor(0.96f, 0.94f, 0.89f, 1.f));

	UCanvas* Canvas = nullptr;
	FVector2D Size;
	FDrawToRenderTargetContext Context;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, Target, Canvas, Size, Context);

	if (Canvas)
	{
		const float Side = 32.f;
		const float InnerW = Size.X - Side * 2.f;
		const float InnerH = InnerW;

		Canvas->K2_DrawTexture(Photo,
			FVector2D(Side, Side), FVector2D(InnerW, InnerH),
			FVector2D(0.f, 0.f), FVector2D(1.f, 1.f),
			FLinearColor::White, BLEND_Opaque, 0.f, FVector2D(0.5f, 0.5f));

		// ---- Título en el borde inferior ----
		const FString Text = Title.ToString();
		UFont* Font = PolaroidFont ? PolaroidFont.Get() : GEngine->GetLargeFont();

		if (!Text.IsEmpty() && Font)
		{
			// Si el título es largo, se achica para que entre en el ancho de la foto.
			const FVector2D Len = Canvas->K2_StrLen(Font, Text);
			float Scale = PolaroidTextScale;
			if (Len.X > KINDA_SMALL_NUMBER)
			{
				Scale = FMath::Min(Scale, InnerW / Len.X);
			}

			const float BandTop = Side + InnerH;
			const float BandCenterY = BandTop + (Size.Y - BandTop) * 0.5f;

			Canvas->K2_DrawText(Font, Text,
				FVector2D(Size.X * 0.5f, BandCenterY), FVector2D(Scale, Scale),
				PolaroidTextColor, 0.f, FLinearColor::Transparent, FVector2D::ZeroVector,
				true /*centrar X*/, true /*centrar Y*/, false, FLinearColor::Black);
		}
	}

	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);
}

