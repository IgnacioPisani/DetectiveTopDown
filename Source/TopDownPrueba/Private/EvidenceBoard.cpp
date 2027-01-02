#include "EvidenceBoard.h"

#include "EvidenceCaptionWidget.h"
#include "EvidenceSubsystem.h"
#include "PickableComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "EvidenceBoard"

// Separación del corcho, de atrás hacia adelante.
static constexpr float LiftSlot = 0.5f;
static constexpr float LiftNote = 0.8f;
static constexpr float LiftPhoto = 1.2f;
static constexpr float LiftHeld = 9.f;

// El modelo del pin viene inclinado: punta de la aguja y dirección hacia la cabeza.
static const FVector PinTip(-0.30f, -0.34f, -1.f);
static const FVector PinAxis = FVector(0.59f, 0.67f, 2.05f).GetSafeNormal();
static constexpr float PinLength = 2.1f;

// Los papeles con este stencil quedan afuera del filtro Kuwahara (ver el final de Kuwaharaplus):
// si no, la letra de las pistas y de las polaroids no se lee.
static constexpr int32 SharpStencil = 77;

static void SetSharp(UStaticMeshComponent* Comp, bool bSharp)
{
	if (Comp)
	{
		Comp->SetCustomDepthStencilValue(SharpStencil);
		Comp->SetRenderCustomDepth(bSharp);
	}
}

static constexpr int32 ThreadSegments = 10;
static constexpr float RevealTime = 1.1f;  // hilo + hueco + nota
static constexpr float ThreadShare = 0.6f; // parte de ese tiempo que usa el hilo

AEvidenceBoard::AEvidenceBoard()
{
	PrimaryActorTick.bCanEverTick = true;

	BoardMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoardMesh"));
	SetRootComponent(BoardMesh);

	UseLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("UseLight"));
	UseLight->SetupAttachment(BoardMesh);
	UseLight->SetLightColor(FLinearColor(1.f, 0.86f, 0.66f));
	UseLight->SetIntensityUnits(ELightUnits::Candelas);
	UseLight->SetIntensity(0.f);
	UseLight->SetAttenuationRadius(420.f);
	UseLight->SetInnerConeAngle(20.f);
	UseLight->SetOuterConeAngle(60.f);
	UseLight->SetVisibility(false);

	Pickable = CreateDefaultSubobject<UPickableComponent>(TEXT("Pickable"));
	Pickable->Mode = EInteractionMode::EnterSubScene;
	Pickable->bWalkToInteract = true;
	Pickable->ApproachAcceptanceRadius = 20.f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Board(TEXT("/Game/DetectiveStart/Assets/Meshes/Props/SM_Pinboard_Cork"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Pin(TEXT("/Game/DetectiveStart/Assets/Meshes/Props/SM_Pin"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paper(TEXT("/Game/Evidence/M_EvidencePaper"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EmptySlot(TEXT("/Game/Evidence/M_EvidenceSlot"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Thread(TEXT("/Game/Evidence/M_EvidenceThread"));
	static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Game/Widget/Fuentes/Satisfy-Regular_Font"));

	BoardMesh->SetStaticMesh(Board.Object);
	PinMesh = Pin.Object;
	PaperMesh = Plane.Object;
	ThreadMesh = Cylinder.Object;
	PaperMaterial = Paper.Object;
	SlotMaterial = EmptySlot.Object;
	ThreadMaterial = Thread.Object;
	NoteFont = Font.Object;

	WrongText = LOCTEXT("Wrong", "That doesn't fit here.");
	NoPhotosText = LOCTEXT("NoPhotos", "I need a photo for this.");
	CompletedText = LOCTEXT("Completed", "It all connects.");
}

// ------------------------------------------------------------------
// Ciclo de vida
// ------------------------------------------------------------------

void AEvidenceBoard::BeginPlay()
{
	Super::BeginPlay();

	if (UEvidenceSubsystem* Ev = GetEvidence())
	{
		Ev->OnEvidenceChanged.AddUniqueDynamic(this, &AEvidenceBoard::SyncFromEvidence);
	}
	SyncFromEvidence();
}

void AEvidenceBoard::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UEvidenceSubsystem* Ev = GetEvidence())
	{
		Ev->OnEvidenceChanged.RemoveDynamic(this, &AEvidenceBoard::SyncFromEvidence);
	}
	Super::EndPlay(Reason);
}

UEvidenceSubsystem* AEvidenceBoard::GetEvidence() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UEvidenceSubsystem>() : nullptr;
}

void AEvidenceBoard::ResetViews()
{
	auto Kill = [](const TWeakObjectPtr<UStaticMeshComponent>& C)
	{
		if (C.IsValid()) C->DestroyComponent();
	};
	for (const FPhoto& P : Photos) Kill(P.Comp);
	for (const FNodeView& V : Views)
	{
		Kill(V.SlotComp);
		Kill(V.NoteComp);
		Kill(V.PinComp);
		for (const TWeakObjectPtr<UStaticMeshComponent>& C : V.Thread) Kill(C);
	}
	Photos.Reset();
	Views.Reset();
	NoteTextures.Reset();
	HeldId = HoveredId = NAME_None;
}

/** El subsistema manda: guarda qué fotos hay y cuáles están pinchadas. Acá solo se dibuja. */
void AEvidenceBoard::SyncFromEvidence()
{
	UEvidenceSubsystem* Ev = GetEvidence();
	if (!Ev) return;

	// Se borró el caso (o es la primera vez): se arma de cero, sin animar.
	bool bRebuild = Views.Num() != Nodes.Num();
	for (const FPhoto& P : Photos)
	{
		bRebuild |= !Ev->IsCaptured(P.Id) || (P.bPinned && !Ev->IsPinned(P.Id));
	}
	for (int32 i = 0; i < Views.Num() && !bRebuild; ++i)
	{
		bRebuild |= Views[i].bPinned && !Ev->IsPinned(Nodes[i].EvidenceId);
	}
	if (bRebuild)
	{
		ResetViews();
		Views.SetNum(Nodes.Num());
	}

	for (const FEvidenceSlot& S : Ev->GetSlots())
	{
		if (!S.bCaptured || Photos.ContainsByPredicate([&S](const FPhoto& P) { return P.Id == S.Id; })) continue;

		UStaticMeshComponent* Comp = AddPart(PaperMesh, PaperMaterial);
		if (UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(0))
		{
			MID->SetTextureParameterValue(TEXT("Photo"), S.Image);
		}

		FPhoto& P = Photos.AddDefaulted_GetRef();
		P.Id = S.Id;
		P.Comp = Comp;
		P.Scale = bRebuild ? 1.f : 0.f;
	}

	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		const bool bOpen = Nodes[i].ParentId.IsNone() || Ev->IsPinned(Nodes[i].ParentId);
		if (bOpen && !Views[i].bRevealed) RevealNode(i, bRebuild);
		if (Ev->IsPinned(Nodes[i].EvidenceId) && !Views[i].bPinned) PinNode(i, bRebuild);
	}

	LayoutTray();
	if (bRebuild)
	{
		for (FPhoto& P : Photos) P.Pos = P.Goal;
	}
	RequestOpenEvidence();
}

/** Un hueco abierto habilita a fotografiar su respuesta. */
void AEvidenceBoard::RequestOpenEvidence()
{
	UEvidenceSubsystem* Ev = GetEvidence();
	for (int32 i = 0; Ev && i < Nodes.Num(); ++i)
	{
		if (Views[i].bRevealed && !Ev->IsCaptured(Nodes[i].EvidenceId))
		{
			Ev->RequestEvidence(Nodes[i].EvidenceId);
		}
	}
}

bool AEvidenceBoard::IsCompleted() const
{
	const UEvidenceSubsystem* Ev = GetEvidence();
	if (!Ev || Nodes.Num() == 0) return false;
	for (const FEvidenceBoardNode& N : Nodes)
	{
		if (!Ev->IsPinned(N.EvidenceId)) return false;
	}
	return true;
}

// ------------------------------------------------------------------
// Uso
// ------------------------------------------------------------------

FTransform AEvidenceBoard::GetViewTransform() const
{
	const FVector Center = GetActorTransform().TransformPosition(BoardCenter);
	const FVector Forward = GetActorForwardVector(); // del frente del tablero hacia la pared
	return FTransform(Forward.Rotation(), Center - Forward * ViewDistance);
}

void AEvidenceBoard::BeginUse(APlayerController* PC, UEvidenceCaptionWidget* InCaption)
{
	User = PC;
	Caption = InCaption;
	HeldId = HoveredId = NAME_None;
	for (const FPhoto& P : Photos) SetSharp(P.Comp.Get(), true);
	for (const FNodeView& V : Views) SetSharp(V.NoteComp.Get(), true);

	if (UseLightIntensity > 0.f)
	{
		UseLight->SetWorldLocationAndRotation(
			GetActorTransform().TransformPosition(BoardCenter + FVector(-ViewDistance * 0.9f, 0.f, 70.f)),
			(GetActorQuat() * FRotator(-27.f, 0.f, 0.f).Quaternion()).Rotator());
		UseLight->SetIntensity(UseLightIntensity);
		UseLight->SetVisibility(true);
	}
}

void AEvidenceBoard::EndUse()
{
	ReleaseCursor();
	if (APlayerController* PC = User.Get())
	{
		PC->CurrentMouseCursor = PC->DefaultMouseCursor;
	}
	if (Caption) Caption->SetHint(FText::GetEmpty());
	User = nullptr;
	Caption = nullptr;
	HoveredId = NAME_None;
	UseLight->SetVisibility(false);

	// Desde la habitación vuelve a ser parte del cuadro.
	for (const FPhoto& P : Photos) SetSharp(P.Comp.Get(), false);
	for (const FNodeView& V : Views) SetSharp(V.NoteComp.Get(), false);
}

void AEvidenceBoard::PressCursor()
{
	FVector2D Point;
	if (!User.IsValid() || !GetCursorOnBoard(LiftPhoto, Point)) return;

	const int32 Index = FindPhotoUnder(Point);
	if (Index == INDEX_NONE) return;

	HeldId = Photos[Index].Id;
	GrabOffset = FVector2D(Photos[Index].Pos.X, Photos[Index].Pos.Y) - Point;
	Play(GrabSound);
}

void AEvidenceBoard::ReleaseCursor()
{
	if (HeldId.IsNone()) return;

	const FName Id = HeldId;
	HeldId = NAME_None;

	FPhoto* Photo = Photos.FindByPredicate([Id](const FPhoto& P) { return P.Id == Id; });
	UEvidenceSubsystem* Ev = GetEvidence();
	if (!Photo || !Ev) return;

	const int32 Node = FindOpenSlotNear(FVector2D(Photo->Goal.X, Photo->Goal.Y));
	if (Node != INDEX_NONE && Nodes[Node].EvidenceId == Id)
	{
		Ev->PinEvidence(Id); // avisa el cambio y SyncFromEvidence clava el pin y abre lo que sigue
		Play(PinSound);
		OnEvidencePinned.Broadcast(Id);
		if (IsCompleted())
		{
			if (Caption) Caption->ShowMessage(CompletedText, 4.f);
			OnBoardCompleted.Broadcast();
		}
		return;
	}

	if (Node != INDEX_NONE)
	{
		Photo->Shake = 0.45f;
		Play(WrongSound);
		if (Caption) Caption->ShowMessage(WrongText, 1.8f);
	}
	LayoutTray(); // vuelve a su lugar
}

// ------------------------------------------------------------------
// Armado
// ------------------------------------------------------------------

FVector AEvidenceBoard::ToLocal(const FVector& P) const
{
	return BoardCenter + FVector(-P.Z, P.X, P.Y);
}

UStaticMeshComponent* AEvidenceBoard::AddPart(UStaticMesh* Mesh, UMaterialInterface* Material)
{
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetStaticMesh(Mesh);
	if (Material) Comp->SetMaterial(0, Material);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision); // el mouse se resuelve con cuentas, no con trazas
	Comp->SetCanEverAffectNavigation(false);
	Comp->SetupAttachment(BoardMesh);
	Comp->RegisterComponent();
	if (Material && Material == PaperMaterial && User.IsValid()) SetSharp(Comp, true);
	return Comp;
}

void AEvidenceBoard::PlacePaper(UStaticMeshComponent* Comp, const FVector& BoardPos, float Angle, const FVector2D& Size) const
{
	if (!Comp) return;
	// El plano del motor mide 100: su X es la derecha de la imagen, su Y es hacia abajo.
	const FQuat Face = FRotationMatrix::MakeFromXY(FVector::RightVector, FVector::DownVector).ToQuat();
	const FQuat Tilt(FVector::ForwardVector, FMath::DegreesToRadians(Angle));
	Comp->SetRelativeTransform(FTransform(Tilt * Face, ToLocal(BoardPos),
		FVector(FMath::Max(Size.X, 0.01f) / 100.f, FMath::Max(Size.Y, 0.01f) / 100.f, 1.f)));
}

void AEvidenceBoard::RevealNode(int32 Index, bool bInstant)
{
	FNodeView& V = Views[Index];
	const FEvidenceBoardNode& N = Nodes[Index];
	V.bRevealed = true;
	V.Reveal = bInstant ? 1.f : 0.f;

	if (!bInstant)
	{
		V.Delay = 0.35f; // espera a que el pin entre
		for (int32 i = 0; i < Index; ++i)
		{
			if (Nodes[i].ParentId == N.ParentId) V.Delay += 0.3f; // las ramas salen de a una
		}
	}

	V.SlotComp = AddPart(PaperMesh, SlotMaterial);
	V.SlotComp->SetCastShadow(false);
	if (UMaterialInstanceDynamic* MID = V.SlotComp->CreateDynamicMaterialInstance(0))
	{
		MID->SetVectorParameterValue(TEXT("Size"), FLinearColor(PhotoSize.X, PhotoSize.Y, 0.f, 0.f));
	}

	V.NoteComp = AddPart(PaperMesh, PaperMaterial);
	if (UMaterialInstanceDynamic* MID = V.NoteComp->CreateDynamicMaterialInstance(0))
	{
		MID->SetTextureParameterValue(TEXT("Photo"), DrawNote(N.Clue));
	}

	if (!N.ParentId.IsNone()) BuildThread(Index);
	TickNode(Index, 0.f);
}

void AEvidenceBoard::PinNode(int32 Index, bool bInstant)
{
	FNodeView& V = Views[Index];
	V.bPinned = true;
	V.PinT = bInstant ? 1.f : 0.f;
	V.PinComp = AddPart(PinMesh, nullptr);
	if (V.SlotComp.IsValid()) V.SlotComp->SetVisibility(false);

	const FName Id = Nodes[Index].EvidenceId;
	if (FPhoto* Photo = Photos.FindByPredicate([Id](const FPhoto& P) { return P.Id == Id; }))
	{
		FRandomStream Rand(Index * 7919 + 13);
		Photo->bPinned = true;
		Photo->Goal = FVector(Nodes[Index].Position, LiftPhoto);
		Photo->GoalAngle = Rand.FRandRange(-3.f, 3.f);
		if (bInstant) Photo->Pos = Photo->Goal;
	}
	TickNode(Index, 0.f);
}

/** Cabeza del pin: de ahí salen y ahí llegan los hilos. */
FVector AEvidenceBoard::PinHead(int32 Index) const
{
	return FVector(Nodes[Index].Position + FVector2D(0.f, PhotoSize.Y * 0.5f - 2.5f), LiftPhoto + PinLength * PinScale * 0.55f);
}

void AEvidenceBoard::BuildThread(int32 Index)
{
	if (FindNode(Nodes[Index].ParentId) == INDEX_NONE) return;
	for (int32 i = 0; i < ThreadSegments; ++i)
	{
		UStaticMeshComponent* Seg = AddPart(ThreadMesh, ThreadMaterial);
		Seg->SetVisibility(false);
		Views[Index].Thread.Add(Seg);
	}
}

/** Las fotos sin pinchar, en columna a la derecha; si son muchas se pisan un poco. */
void AEvidenceBoard::LayoutTray()
{
	TArray<FPhoto*> Loose;
	for (FPhoto& P : Photos)
	{
		if (!P.bPinned && P.Id != HeldId) Loose.Add(&P);
	}
	const float Usable = TrayHeight - PhotoSize.Y;
	const float Step = Loose.Num() > 1 ? FMath::Min(PhotoSize.Y + 4.f, Usable / (Loose.Num() - 1)) : 0.f;

	for (int32 i = 0; i < Loose.Num(); ++i)
	{
		FRandomStream Rand(GetTypeHash(Loose[i]->Id.ToString()));
		const float Y = TrayCenter.Y + Step * ((Loose.Num() - 1) * 0.5f - i);
		Loose[i]->Goal = FVector(TrayCenter.X + Rand.FRandRange(-2.f, 2.f), Y, LiftPhoto + i * 0.25f);
		Loose[i]->GoalAngle = Rand.FRandRange(-7.f, 7.f);
	}
}

UTextureRenderTarget2D* AEvidenceBoard::DrawNote(const FText& Text)
{
	const int32 W = 768;
	const int32 H = FMath::Max(64, FMath::RoundToInt(W * NoteSize.Y / NoteSize.X));

	UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(this);
	RT->RenderTargetFormat = RTF_RGBA8;
	RT->ClearColor = FLinearColor(0.93f, 0.87f, 0.66f, 1.f);
	RT->InitAutoFormat(W, H);
	RT->UpdateResourceImmediate(true);
	NoteTextures.Add(RT);

	UCanvas* Canvas = nullptr;
	FVector2D Size;
	FDrawToRenderTargetContext Context;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, RT, Canvas, Size, Context);
	if (Canvas && NoteFont)
	{
		// Se prueba del texto más grande al más chico hasta que entra, cortando por palabras.
		TArray<FString> Words;
		Text.ToString().ParseIntoArrayWS(Words);
		TArray<FString> Lines;
		float Scale = 4.f;
		float LineH = 0.f;
		for (; Scale > 0.4f; Scale -= 0.1f)
		{
			Lines.Reset();
			FString Line;
			bool bFits = true;
			for (const FString& Word : Words)
			{
				const FString Try = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
				if (Canvas->K2_StrLen(NoteFont, Try).X * Scale <= W * 0.9f)
				{
					Line = Try;
					continue;
				}
				bFits &= !Line.IsEmpty();
				Lines.Add(Line);
				Line = Word;
				bFits &= Canvas->K2_StrLen(NoteFont, Word).X * Scale <= W * 0.9f;
			}
			Lines.Add(Line);
			LineH = Canvas->K2_StrLen(NoteFont, TEXT("Ag")).Y * Scale * 0.92f;
			if (bFits && LineH * Lines.Num() <= H * 0.9f) break;
		}
		for (int32 i = 0; i < Lines.Num(); ++i)
		{
			const float Y = H * 0.5f + (i - (Lines.Num() - 1) * 0.5f) * LineH;
			Canvas->K2_DrawText(NoteFont, Lines[i], FVector2D(W * 0.5f, Y), FVector2D(Scale, Scale),
				FLinearColor(0.1f, 0.1f, 0.22f), 0.f, FLinearColor::Transparent, FVector2D::ZeroVector,
				true, true, false, FLinearColor::Black);
		}
	}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);
	return RT;
}

// ------------------------------------------------------------------
// Mouse
// ------------------------------------------------------------------

bool AEvidenceBoard::GetCursorOnBoard(float Lift, FVector2D& Out) const
{
	FVector Origin, Dir;
	if (!User.IsValid() || !User->DeprojectMousePositionToWorld(Origin, Dir)) return false;

	const FTransform T = GetActorTransform();
	const FVector O = T.InverseTransformPosition(Origin) - BoardCenter;
	const FVector D = T.InverseTransformVectorNoScale(Dir);
	if (D.X < KINDA_SMALL_NUMBER) return false;

	const FVector Hit = O + D * ((-Lift - O.X) / D.X);
	Out = FVector2D(Hit.Y, Hit.Z);
	return true;
}

int32 AEvidenceBoard::FindPhotoUnder(const FVector2D& Point) const
{
	int32 Best = INDEX_NONE;
	for (int32 i = 0; i < Photos.Num(); ++i)
	{
		const FPhoto& P = Photos[i];
		if (P.bPinned) continue;
		if (FMath::Abs(Point.X - P.Pos.X) > PhotoSize.X * 0.5f || FMath::Abs(Point.Y - P.Pos.Y) > PhotoSize.Y * 0.5f) continue;
		if (Best == INDEX_NONE || P.Goal.Z > Photos[Best].Goal.Z) Best = i; // la de más adelante
	}
	return Best;
}

int32 AEvidenceBoard::FindOpenSlotNear(const FVector2D& Point) const
{
	int32 Best = INDEX_NONE;
	float BestDist = DropRadius;
	for (int32 i = 0; i < Views.Num(); ++i)
	{
		if (!Views[i].bRevealed || Views[i].bPinned || Views[i].Reveal < 1.f) continue;
		const float Dist = FVector2D::Distance(Point, Nodes[i].Position);
		if (Dist < BestDist)
		{
			BestDist = Dist;
			Best = i;
		}
	}
	return Best;
}

int32 AEvidenceBoard::FindNode(FName EvidenceId) const
{
	return Nodes.IndexOfByPredicate([EvidenceId](const FEvidenceBoardNode& N) { return N.EvidenceId == EvidenceId; });
}

// ------------------------------------------------------------------
// Tick
// ------------------------------------------------------------------

void AEvidenceBoard::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	FVector2D Point;
	HoveredId = NAME_None;
	int32 Target = INDEX_NONE;

	if (User.IsValid())
	{
		if (!HeldId.IsNone())
		{
			FPhoto* Held = Photos.FindByPredicate([this](const FPhoto& P) { return P.Id == HeldId; });
			if (Held && GetCursorOnBoard(LiftHeld, Point))
			{
				const FVector2D To = Point + GrabOffset;
				Held->Goal = FVector(FMath::Clamp(To.X, -118.f, 118.f), FMath::Clamp(To.Y, -78.f, 78.f), LiftHeld);
				Held->GoalAngle = FMath::Clamp((Held->Goal.X - Held->Pos.X) * 0.9f, -14.f, 14.f); // se hamaca al moverla
				Target = FindOpenSlotNear(FVector2D(Held->Goal.X, Held->Goal.Y));
			}
		}
		else if (GetCursorOnBoard(LiftPhoto, Point))
		{
			const int32 Under = FindPhotoUnder(Point);
			if (Under != INDEX_NONE) HoveredId = Photos[Under].Id;
		}
		User->CurrentMouseCursor = !HeldId.IsNone() ? EMouseCursor::GrabHandClosed
			: !HoveredId.IsNone() ? EMouseCursor::GrabHand : User->DefaultMouseCursor.GetValue();
		UpdateHint();
	}

	for (int32 i = 0; i < Views.Num(); ++i)
	{
		if (!Views[i].bRevealed) continue;
		TickNode(i, DeltaTime);
		if (Views[i].SlotComp.IsValid())
		{
			if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Views[i].SlotComp->GetMaterial(0)))
			{
				MID->SetScalarParameterValue(TEXT("Highlight"), i == Target ? 1.f : 0.f);
			}
		}
	}
	for (FPhoto& P : Photos)
	{
		TickPhoto(P, P.Id == HeldId, P.Id == HoveredId, DeltaTime);
	}
}

void AEvidenceBoard::TickPhoto(FPhoto& P, bool bHeld, bool bHovered, float DeltaTime)
{
	const float Speed = bHeld ? 22.f : 9.f;
	P.Scale = FMath::FInterpTo(P.Scale, bHeld || bHovered ? 1.06f : 1.f, DeltaTime, 10.f);
	P.Pos = FMath::VInterpTo(P.Pos, P.Goal + FVector(0.f, 0.f, bHovered ? 1.5f : 0.f), DeltaTime, Speed);
	P.Angle = FMath::FInterpTo(P.Angle, P.GoalAngle, DeltaTime, 10.f);
	P.Shake = FMath::Max(0.f, P.Shake - DeltaTime);

	const float Wobble = P.Shake > 0.f ? FMath::Sin(P.Shake * 45.f) * 10.f * P.Shake : 0.f;
	PlacePaper(P.Comp.Get(), P.Pos + FVector(Wobble, 0.f, 0.f), P.Angle + Wobble, PhotoSize * P.Scale);
}

void AEvidenceBoard::TickNode(int32 Index, float DeltaTime)
{
	FNodeView& V = Views[Index];
	const FEvidenceBoardNode& N = Nodes[Index];

	if (V.Delay > 0.f)
	{
		V.Delay -= DeltaTime;
	}
	else
	{
		V.Reveal = FMath::Min(1.f, V.Reveal + DeltaTime / RevealTime);
	}

	// Sin hilo no hay que esperarlo.
	const float Share = V.Thread.Num() > 0 ? ThreadShare : 0.f;
	const float Appear = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp((V.Reveal - Share) / (1.f - Share), 0.f, 1.f), 3.f);

	PlacePaper(V.SlotComp.Get(), FVector(N.Position, LiftSlot), 0.f, PhotoSize * FMath::Max(Appear, 0.001f));
	FRandomStream Rand(Index * 31 + 5);
	PlacePaper(V.NoteComp.Get(), FVector(N.Position - FVector2D(0.f, (PhotoSize.Y + NoteSize.Y) * 0.5f + 1.5f), LiftNote),
		Rand.FRandRange(-2.5f, 2.5f), NoteSize * FMath::Max(Appear, 0.001f));

	// Hilo: cuelga un poco y crece desde el pin del que sale.
	const int32 Parent = FindNode(N.ParentId);
	if (V.Thread.Num() > 0 && Parent != INDEX_NONE)
	{
		const float Grown = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(V.Reveal / ThreadShare, 0.f, 1.f), 2.f) * V.Thread.Num();
		const FVector A = PinHead(Parent);
		const FVector B = PinHead(Index);
		const float Sag = FVector::Dist(A, B) * 0.05f;
		auto At = [&](float T)
		{
			return ToLocal(FMath::Lerp(A, B, T) - FVector(0.f, 4.f * Sag * T * (1.f - T), 0.f));
		};
		for (int32 i = 0; i < V.Thread.Num(); ++i)
		{
			UStaticMeshComponent* Seg = V.Thread[i].Get();
			if (!Seg) continue;
			const float Part = FMath::Clamp(Grown - i, 0.f, 1.f);
			Seg->SetVisibility(Part > 0.01f);
			const FVector P0 = At(float(i) / V.Thread.Num());
			const FVector P1 = At((i + Part) / V.Thread.Num());
			const FVector Dir = P1 - P0;
			Seg->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(Dir).ToQuat(), (P0 + P1) * 0.5f,
				FVector(ThreadThickness / 100.f, ThreadThickness / 100.f, FMath::Max(Dir.Size() * 1.03f, 0.01f) / 100.f)));
		}
	}

	// Pin: entra desde adelante y se clava.
	if (UStaticMeshComponent* Pin = V.PinComp.Get())
	{
		V.PinT = FMath::Min(1.f, V.PinT + DeltaTime / 0.28f);
		const float Out = (1.f - FMath::InterpEaseIn(0.f, 1.f, V.PinT, 2.5f)) * 30.f;
		const FQuat Rot = FQuat::FindBetweenNormals(PinAxis, FVector(-1.f, 0.12f, 0.3f).GetSafeNormal());
		FVector Tip = PinHead(Index);
		Tip.Z = Out - 0.5f;
		Pin->SetRelativeTransform(FTransform(Rot, ToLocal(Tip) - Rot.RotateVector(PinTip * PinScale), FVector(PinScale)));
	}
}

/** Abajo de la pantalla se lee la pista del hueco que está bajo el mouse. */
void AEvidenceBoard::UpdateHint()
{
	if (!Caption) return;

	FVector2D Point;
	FText Hint;
	if (GetCursorOnBoard(LiftNote, Point))
	{
		for (int32 i = 0; i < Nodes.Num(); ++i)
		{
			if (!Views[i].bRevealed || Views[i].Reveal < 1.f) continue;
			const FVector2D D = Point - Nodes[i].Position;
			if (FMath::Abs(D.X) < NoteSize.X * 0.5f && D.Y < PhotoSize.Y * 0.5f && D.Y > -PhotoSize.Y * 0.5f - NoteSize.Y - 2.f)
			{
				const bool bHasLoose = Photos.ContainsByPredicate([](const FPhoto& P) { return !P.bPinned; });
				Hint = Views[i].bPinned || bHasLoose ? Nodes[i].Clue
					: FText::Format(LOCTEXT("ClueNoPhoto", "{0}  {1}"), Nodes[i].Clue, NoPhotosText);
				break;
			}
		}
	}
	Caption->SetHint(Hint);
}

void AEvidenceBoard::Play(USoundBase* Sound) const
{
	if (Sound) UGameplayStatics::PlaySound2D(this, Sound);
}

#undef LOCTEXT_NAMESPACE
