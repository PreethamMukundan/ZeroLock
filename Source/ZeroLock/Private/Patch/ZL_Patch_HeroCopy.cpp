// Copyright Preetham Mukundan (C) 2026


#include "Patch/ZL_Patch_HeroCopy.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Net/UnrealNetwork.h"
#include "ZeroLock/ZeroLockCharacter.h"

AZL_Patch_HeroCopy::AZL_Patch_HeroCopy()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the hero moved this frame.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = true;
	SetReplicatingMovement(false);
	bAlwaysRelevant = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;
}

void AZL_Patch_HeroCopy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AZL_Patch_HeroCopy, Hero, COND_InitialOnly);
}

void AZL_Patch_HeroCopy::OnRep_Hero()
{
	SetupFromHero();
}

void AZL_Patch_HeroCopy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bSetUp)
	{
		SetupFromHero();
		if (!bSetUp)
		{
			return;
		}
	}
	FTransform Transform;
	if (GetCopyTransform(DeltaSeconds, Transform))
	{
		SetActorTransform(Transform);
	}
}

void AZL_Patch_HeroCopy::SetupFromHero()
{
	if (bSetUp || !IsValid(Hero) || !Hero->GetMesh())
	{
		return;
	}
	bSetUp = true;

	USkeletalMeshComponent* HeroMesh = Hero->GetMesh();
	Mesh->SetSkeletalMeshAsset(HeroMesh->GetSkeletalMeshAsset());
	FTransform Relative = HeroMesh->GetRelativeTransform();
	if (bMirrorPose)
	{
		FVector Scale = Relative.GetScale3D();
		Scale.Y = -Scale.Y;
		Relative.SetScale3D(Scale);
	}
	Mesh->SetRelativeTransform(Relative);
	for (int32 Index = 0; Index < HeroMesh->GetNumMaterials(); ++Index)
	{
		Mesh->SetMaterial(Index, BodyMaterial ? BodyMaterial.Get() : HeroMesh->GetMaterial(Index));
	}
	if (OverlayMaterial)
	{
		Mesh->SetOverlayMaterial(OverlayMaterial);
	}
	Mesh->SetLeaderPoseComponent(HeroMesh);
	SetActorTransform(Hero->GetActorTransform());
	if (LoopCue.IsValid())
	{
		ZLKitCue::AddLocal(this, LoopCue);
	}
	OnHeroReady();
}

void AZL_Patch_HeroCopy::OnHeroReady()
{
}

void AZL_Patch_HeroCopy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (LoopCue.IsValid() && bSetUp)
	{
		ZLKitCue::RemoveLocal(this, LoopCue);
	}
	if (Mesh)
	{
		Mesh->SetLeaderPoseComponent(nullptr);
	}
	Super::EndPlay(EndPlayReason);
}
