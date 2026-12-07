// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HeroKit/ZL_KitCue.h"
#include "ZL_Patch_HeroCopy.generated.h"

class AZeroLockCharacter;
class UMaterialInterface;
class USkeletalMeshComponent;

/**
 * A visual copy of Patch (no collision, can't be hit): his skeletal mesh following his pose (leader pose), with
 * OverlayMaterial on top. Replicated with its Hero; every machine moves it itself each tick (GetCopyTransform), so it
 * needs no movement replication. Base of the Rollback echo.
 */
UCLASS(Abstract)
class ZEROLOCK_API AZL_Patch_HeroCopy : public AActor
{
	GENERATED_BODY()

public:
	AZL_Patch_HeroCopy();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Server, before FinishSpawning. */
	void SetHero(AZeroLockCharacter* InHero) { Hero = InHero; }
	AZeroLockCharacter* GetHero() const { return Hero; }

protected:
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Copy")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Copy")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	/** Drawn over the whole copy (glitch/hologram look). */
	UPROPERTY(EditDefaultsOnly, Category = "Copy")
	TObjectPtr<UMaterialInterface> OverlayMaterial;

	/** Replaces every mesh material (empty = keep Patch's). */
	UPROPERTY(EditDefaultsOnly, Category = "Copy")
	TObjectPtr<UMaterialInterface> BodyMaterial;

	/** Mirror the pose left/right (mesh scale Y -1). */
	UPROPERTY(EditDefaultsOnly, Category = "Copy")
	bool bMirrorPose = false;

	/** Looping cue on the copy for its whole life (this machine only). */
	UPROPERTY(EditDefaultsOnly, Category = "Effects", meta = (Categories = "GameplayCue"))
	FGameplayTag LoopCue;

	/** Where the copy's actor (= Patch's actor) transform is this frame. False = keep the current one. */
	virtual bool GetCopyTransform(float DeltaSeconds, FTransform& OutTransform) { return false; }

	/** Every machine, once Hero is known. */
	virtual void OnHeroReady();

	UPROPERTY(ReplicatedUsing = OnRep_Hero)
	TObjectPtr<AZeroLockCharacter> Hero;

private:
	UFUNCTION()
	void OnRep_Hero();

	void SetupFromHero();
	bool bSetUp = false;
};
