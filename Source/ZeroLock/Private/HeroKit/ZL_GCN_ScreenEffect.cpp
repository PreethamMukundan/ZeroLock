// Copyright Preetham Mukundan (C) 2026


#include "HeroKit/ZL_GCN_ScreenEffect.h"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Mover/ZeroMoverPawn.h"

AZL_GCN_ScreenEffect::AZL_GCN_ScreenEffect()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

bool AZL_GCN_ScreenEffect::OnActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
	const bool bResult = Super::OnActive_Implementation(MyTarget, Parameters);
	ClearScreen();

	const AZeroMoverPawn* Pawn = Cast<AZeroMoverPawn>(MyTarget);
	if (!Pawn || !Pawn->IsLocallyControlled() || !Pawn->IsPlayerControlled())
	{
		return bResult;
	}

	if (PostProcessMaterial)
	{
		if (UCameraComponent* Camera = Pawn->GetFollowCamera())
		{
			ActiveMaterial = UMaterialInstanceDynamic::Create(PostProcessMaterial, this);
			ActiveMaterial->SetScalarParameterValue(TEXT("Intensity"), FadeInTime > 0.f ? 0.f : 1.f);
			Camera->PostProcessSettings.AddBlendable(ActiveMaterial, 1.0f);
			ActiveCamera = Camera;
			Elapsed = 0.f;
			SetActorTickEnabled(FadeInTime > 0.f);
		}
	}

	if (ScreenWidget)
	{
		if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			ActiveWidget = CreateWidget<UUserWidget>(PC, ScreenWidget);
			if (ActiveWidget)
			{
				ActiveWidget->AddToPlayerScreen(WidgetZOrder);
			}
		}
	}
	return bResult;
}

void AZL_GCN_ScreenEffect::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!ActiveMaterial)
	{
		SetActorTickEnabled(false);
		return;
	}
	Elapsed += DeltaSeconds;
	const float Alpha = FadeInTime > 0.f ? FMath::Clamp(Elapsed / FadeInTime, 0.f, 1.f) : 1.f;
	ActiveMaterial->SetScalarParameterValue(TEXT("Intensity"), Alpha);
	if (Alpha >= 1.f)
	{
		SetActorTickEnabled(false);
	}
}

bool AZL_GCN_ScreenEffect::OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
	ClearScreen();
	return Super::OnRemove_Implementation(MyTarget, Parameters);
}

void AZL_GCN_ScreenEffect::ClearScreen()
{
	if (ActiveMaterial)
	{
		if (UCameraComponent* Camera = ActiveCamera.Get())
		{
			Camera->PostProcessSettings.RemoveBlendable(ActiveMaterial);
		}
		ActiveMaterial = nullptr;
	}
	ActiveCamera.Reset();
	if (ActiveWidget)
	{
		ActiveWidget->RemoveFromParent();
		ActiveWidget = nullptr;
	}
	SetActorTickEnabled(false);
}
