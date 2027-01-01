#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ViewmodelLighting.h"
#include "TelefonoWidget.generated.h"

class UButton;
class UTextBlock;
class UImage;
class UTexture2D;
class UFont;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTelefonoCodeComplete, const FString&, Code);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTelefonoCallResult);

/** Zona rectangular sobre el modelo 3D del teléfono, en espacio local del actor (cm). */
USTRUCT(BlueprintType)
struct FTelefonoAnchor
{
	GENERATED_BODY()

	FTelefonoAnchor() = default;
	FTelefonoAnchor(const FVector& InCenter, const FVector2D& InSize, float InAngle = 0.f)
		: Center(InCenter), Size(InSize), Angle(InAngle) {}

	UPROPERTY(EditAnywhere, Category = "Telefono")
	FVector Center = FVector::ZeroVector;

	/** X = ancho, Y = alto, siguiendo las filas y columnas del teclado. */
	UPROPERTY(EditAnywhere, Category = "Telefono")
	FVector2D Size = FVector2D(1.f, 1.f);

	/** Giro extra respecto del teclado, en grados (ej: el post-it torcido). */
	UPROPERTY(EditAnywhere, Category = "Telefono")
	float Angle = 0.f;
};

UCLASS()
class UTelefonoWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Se dispara cuando se completan los caracteres máximos.
	UPROPERTY(BlueprintAssignable, Category = "Telefono")
	FOnTelefonoCodeComplete OnCodeComplete;

	// Se dispara al apretar "llamar" con el código correcto.
	UPROPERTY(BlueprintAssignable, Category = "Telefono")
	FOnTelefonoCallResult OnCallSuccess;

	// Se dispara al apretar "llamar" con un código incorrecto.
	UPROPERTY(BlueprintAssignable, Category = "Telefono")
	FOnTelefonoCallResult OnCallFailed;

	UFUNCTION(BlueprintCallable, Category = "Telefono")
	void ClearDisplay();

	/** Pega el widget al modelo 3D: cada botón sigue en pantalla a su tecla real.
	 *  Sin actor, el widget usa el diseño plano de siempre. */
	UFUNCTION(BlueprintCallable, Category = "Telefono")
	void AttachToPhone(AActor* InPhone);

	/** Cierra el widget: deja de responder, se desvanece y se saca solo de pantalla. */
	void Dismiss();

	UFUNCTION(BlueprintPure, Category = "Telefono")
	FString GetCurrentCode() const { return CurrentCode; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

	// Posiciones sobre SM_Phone (espacio local). Las 12 teclas salen de estas tres esquinas.
	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FVector Key1Center = FVector(-87.63f, 166.21f, 133.77f);

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FVector Key3Center = FVector(-80.72f, 160.41f, 133.77f);

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FVector KeyStarCenter = FVector(-79.44f, 175.99f, 133.23f);

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FVector2D KeySize = FVector2D(3.3f, 2.6f);

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FTelefonoAnchor DisplayAnchor = FTelefonoAnchor(FVector(-86.6f, 152.75f, 134.06f), FVector2D(22.2f, 3.6f));

	/** Íconos que se dibujan sobre las teclas reales de borrar y llamar. */
	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	TObjectPtr<UTexture2D> DeleteIcon;

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	TObjectPtr<UTexture2D> CallIcon;

	// ---------------- Post-it: el número que se va marcando ----------------
	UPROPERTY(EditAnywhere, Category = "Telefono|Nota")
	FTelefonoAnchor NoteAnchor = FTelefonoAnchor(FVector(-94.5f, 142.9f, 133.7f), FVector2D(11.5f, 6.5f), -6.f);

	UPROPERTY(EditAnywhere, Category = "Telefono|Nota")
	TObjectPtr<UFont> NoteFont;

	UPROPERTY(EditAnywhere, Category = "Telefono|Nota")
	FLinearColor NoteColor = FLinearColor(0.012f, 0.014f, 0.05f, 0.92f);

	// ---------------- Luz real del teléfono ----------------
	/** Centro de la lucecita del modelo (espacio local). */
	UPROPERTY(EditAnywhere, Category = "Telefono|Luz")
	FVector LedCenter = FVector(-73.46f, 155.67f, 133.35f);

	/** Tamaño de la lucecita, en cm. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Luz")
	FVector LedSize = FVector(1.3f, 1.3f, 0.5f);

	UPROPERTY(EditAnywhere, Category = "Telefono|Luz")
	FLinearColor LedIdleColor = FLinearColor(1.f, 0.f, 0.06f);

	UPROPERTY(EditAnywhere, Category = "Telefono|Luz")
	FLinearColor LedSuccessColor = FLinearColor(0.f, 1.f, 0.05f);

	/** Intensidad de la luz, en candelas. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Luz", meta = (ClampMin = "0"))
	float LedIntensity = 0.06f;

	/** Hasta dónde alumbra, en cm. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Luz", meta = (ClampMin = "1"))
	float LedRadius = 30.f;

	/** Altura de la luz sobre la lucecita, en cm. Más alta = mancha más ancha y suave. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Luz", meta = (ClampMin = "0.5"))
	float LedHeight = 3.f;

	/** Brillo propio de la lucecita. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Luz", meta = (ClampMin = "0"))
	float LedGlow = 2.5f;

	UPROPERTY(EditAnywhere, Category = "Telefono|Luz")
	TObjectPtr<UStaticMesh> LedMesh;

	/** Material con el parámetro vectorial "Color". */
	UPROPERTY(EditAnywhere, Category = "Telefono|Luz")
	TObjectPtr<UMaterialInterface> LedMaterial;

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FTelefonoAnchor BorrarAnchor = FTelefonoAnchor(FVector(-70.22f, 160.97f, 133.14f), FVector2D(3.8f, 1.8f));

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FTelefonoAnchor LlamarAnchor = FTelefonoAnchor(FVector(-68.17f, 163.44f, 132.88f), FVector2D(3.7f, 2.4f));

	/** Usa las teclas del modelo como botones: saca las fichas 2D y dibuja solo el número. */
	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	bool bUseRealKeys = true;

	/** Segundos que tarda en aparecer y desaparecer. */
	UPROPERTY(EditAnywhere, Category = "Telefono|3D", meta = (ClampMin = "0"))
	float FadeTime = 0.25f;

	// ---------------- Mano con el auricular (misma estructura que la linterna) ----------------
	/** Mano que sostiene el auricular. Opcional: tamaño y lugar se ajustan en el diseñador. */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> Image_Arm;

	/** Reacción de la mano a la luz de la escena. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Mano", meta = (ShowOnlyInnerProperties))
	FViewmodelLighting Lighting;

	/** Píxeles que viaja desde fuera de pantalla. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Mano")
	float SlideDistance = 650.f;

	UPROPERTY(EditAnywhere, Category = "Telefono|Mano", meta = (ClampMin = "0.05"))
	float SlideInTime = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Telefono|Mano", meta = (ClampMin = "0.05"))
	float SlideOutTime = 0.45f;

	/** Parte izquierda de la imagen que está vacía (0..1): dónde empieza el dibujo. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Mano", meta = (ClampMin = "0", ClampMax = "1"))
	float ArmEmptyFraction = 0.7f;

	/** Espacio mínimo entre los botones y la mano. En pantallas angostas la mano se corre para no taparlos. */
	UPROPERTY(EditAnywhere, Category = "Telefono|Mano")
	float ArmClearance = 25.f;

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FLinearColor KeyLabelColor = FLinearColor(0.02f, 0.015f, 0.015f, 0.9f);

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FLinearColor KeyHoverColor = FLinearColor(1.f, 0.95f, 0.8f, 0.3f);

	UPROPERTY(EditAnywhere, Category = "Telefono|3D")
	FLinearColor KeyPressedColor = FLinearColor(0.f, 0.f, 0.f, 0.45f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telefono", meta = (ClampMin = "1"))
	int32 MaxChars = 4;

	// Código que desbloquea el teléfono.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telefono")
	FString CorrectCode = TEXT("1905");

	// Imagen que reemplaza a Image_0 cuando el código es correcto.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telefono")
	TObjectPtr<UTexture2D> SuccessImage;
// Si está tildado, al acertar el código se completa el nombre en la ficha de la víctima.
UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telefono|Victim")
bool bGivesVictimName = true;

	UPROPERTY(EditAnywhere, Category = "Lockpick|Break")
	TObjectPtr<UTexture2D> BrokenPickTexture;

UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telefono|Victim", meta = (EditCondition = "bGivesVictimName"))
FText VictimNameToGive;

	// Los nombres deben coincidir EXACTO con los del widget.
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> Image_Light;
	// Los nombres deben coincidir EXACTO con los del widget.
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> TextBlock_Display;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_1;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_2;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_3;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_4;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_5;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_6;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_7;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_8;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_9;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_10; // *
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_11; // 0
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_12; // #

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Btn_borrar;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Btn_llamar;

private:
	void AppendChar(TCHAR C);
	void RefreshDisplay();

	struct FPlacedWidget
	{
		TWeakObjectPtr<UWidget> Widget;
		TWeakObjectPtr<UTextBlock> Label; // texto cuyo tamaño acompaña al de la zona
		FTelefonoAnchor Anchor;
		float LabelScale = 0.5f;
	};
	TArray<FPlacedWidget> Placed;
	TWeakObjectPtr<AActor> Phone;
	void UpdatePlacement();

	void SpawnLed();
	void UpdateLed();

	UPROPERTY(Transient)
	TObjectPtr<AActor> LedActor;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> LedLight;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LedMID;

	/** Pantalla digital del aparato: mensajes del teléfono (el número va en el post-it). */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ScreenText;

	void UpdateArm(const FGeometry& MyGeometry, float InDeltaTime);
	float ArmProgress = 0.f; // 0 = fuera, 1 = dentro
	float ArmShift = 0.f;

	float FadeAlpha = 1.f;
	bool bDismissing = false;

	UFUNCTION() void OnBtn1();
	UFUNCTION() void OnBtn2();
	UFUNCTION() void OnBtn3();
	UFUNCTION() void OnBtn4();
	UFUNCTION() void OnBtn5();
	UFUNCTION() void OnBtn6();
	UFUNCTION() void OnBtn7();
	UFUNCTION() void OnBtn8();
	UFUNCTION() void OnBtn9();
	UFUNCTION() void OnBtnStar();
	UFUNCTION() void OnBtn0();
	UFUNCTION() void OnBtnHash();

	UFUNCTION() void OnBorrar();
	UFUNCTION() void OnLlamar();

	FString CurrentCode;
	bool bUnlocked = false;
};