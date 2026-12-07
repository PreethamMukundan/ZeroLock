// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayCueNotify_Static.h"
#include "ZL_Disintegrate.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USkeletalMeshComponent;
class UStaticMesh;

/** Settings for AZL_Disintegrate: a hero breaks into blocks, the blocks stream after him, then rebuild his body. */
USTRUCT(BlueprintType)
struct ZEROLOCK_API FZL_DisintegrateSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1", ClampMax = "400"))
	int32 Count = 160;

	/** cm, each block's size is random in Min..Max. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float BlockSizeMin = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float BlockSizeMax = 8.0f;

	/** cm. Block positions snap to this grid (stepped voxel look). 0 = smooth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float GridSnap = 4.0f;

	/** cm. Blocks sit within this distance of the bone they came from. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float BodySpread = 10.0f;

	/** Seconds for the body to come apart (blocks leave staggered inside it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float BreakTime = 0.2f;

	/** Seconds at the end for the blocks to rebuild the body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float RecombineTime = 0.3f;

	/** cm the blocks bulge out while breaking off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ScatterDistance = 30.0f;

	/** Seconds: the furthest a block trails behind the hero (each block gets 0..this). Longer = longer stream. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float TrailLag = 0.3f;

	/** cm: radius of the stream around the path. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float StreamRadius = 35.0f;

	/** Degrees per second the stream swirls around the path. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float SwirlSpeed = 420.0f;

	/** Glitch jitter re-rolls per second; JitterDistance cm; JitterChance 0..1 of blocks per re-roll. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float StepRate = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float JitterDistance = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0", ClampMax = "1"))
	float JitterChance = 0.25f;

	/** Owner's screen only (the target's own player): extra shapes around his camera, streaming away from it through the
	 *  trip (moving backwards, the world falls away in front of you). 0 = off. Same shapes and materials. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (ClampMin = "0", ClampMax = "200"))
	int32 CameraCount = 45;

	/** cm in front of the camera where they appear and where they fade out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraNear = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraFar = 450.0f;

	/** cm off the view axis: Min keeps the crosshair clear, Max how wide the tunnel is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraMinRadius = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraMaxRadius = 170.0f;

	/** cm/s they fly away from the camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraSpeed = 450.0f;

	/** × the block size (close to the lens they look big already). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraSizeScale = 0.6f;

	/** Hide the hero's mesh while the blocks stand in for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bHideTargetMesh = true;

	/** Seconds when the cue gives none (its RawMagnitude is the travel time). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float DefaultDuration = 1.25f;

	/** Shapes the body breaks into, each block picks one (meshes about 100 cm across, like the engine cube: they are
	 *  scaled by size / 100). Empty = the engine cube. Patch: SM_Glitch_X and SM_Glitch_O. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<TObjectPtr<UStaticMesh>> Shapes;

	/** Degrees per second each shape tumbles (each gets 0.5..1 of it around its own random axis). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float SpinSpeed = 360.0f;

	/** Unlit block material (M_Glitch_Block instances; must allow instanced static meshes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UMaterialInterface> SecondMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0", ClampMax = "1"))
	float SecondShare = 0.3f;
};

/**
 * Local cosmetic (never replicated): the target hero's body comes apart into blocks taken from his bones, the blocks
 * stream after him along the path he actually travels (this machine's view of his movement, so it matches the Mover
 * replication everywhere), then fly back onto his bones and he reappears. Spawned by UZL_GCN_Disintegrate.
 */
UCLASS()
class ZEROLOCK_API AZL_Disintegrate : public AActor
{
	GENERATED_BODY()

public:
	AZL_Disintegrate();

	/** Before FinishSpawning. */
	void Init(AActor* InTarget, const FZL_DisintegrateSettings& InSettings, float InDuration);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FBlock
	{
		int32 Bone = 0;
		FVector BoneOffset = FVector::ZeroVector;
		float Size = 5.0f;
		float Delay = 0.0f;
		float Angle = 0.0f;
		float Radius = 0.0f;
		float Height = 0.0f;
		float BreakStart = 0.0f;
		float RecombineStart = 0.0f;
		FVector ScatterDir = FVector::UpVector;
		FVector Jitter = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		FVector SpinAxis = FVector::UpVector;
		float Spin = 0.0f;
		int32 Pool = 0;
		int32 Instance = INDEX_NONE;
	};

	/** A shape around the owner's camera, in camera space (X forward). */
	struct FCameraBlock
	{
		float Angle = 0.0f;
		float Radius = 0.0f;
		float Phase = 0.0f;
		float Size = 5.0f;
		FQuat Rotation = FQuat::Identity;
		FVector SpinAxis = FVector::UpVector;
		float Spin = 0.0f;
		int32 Pool = 0;
		int32 Instance = INDEX_NONE;
	};

	void SetupCameraBlocks(const TArray<UStaticMesh*>& Shapes);
	void UpdateCameraBlocks(float T);

	struct FTrailPoint
	{
		double Time = 0.0;
		FVector Location = FVector::ZeroVector;
	};

	FVector GetHome(const FBlock& Block) const;
	FVector GetBodyCentre() const;
	FVector GetTrailAt(double Time) const;
	void SetTargetHidden(bool bHide);

	/** One instanced component per shape × material (index = shape * 2 + second material). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pools;

	/** Same, attached to the owner's camera (local space, so they never lag the camera). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> CameraPools;

	TArray<FCameraBlock> CameraBlocks;

	UPROPERTY()
	TObjectPtr<UStaticMesh> DefaultShape;

	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<USkeletalMeshComponent> TargetMesh;
	FZL_DisintegrateSettings Settings;
	float Duration = 1.25f;
	double StartTime = 0.0;
	float StepAccumulator = 0.0f;
	bool bHidTarget = false;
	/** Body centre relative to the mesh component (the capsule centre at the start). */
	FVector CentreOffset = FVector::ZeroVector;
	TArray<FBlock> Blocks;
	TArray<FTrailPoint> Trail;
	/** Children of the mesh (weapon...) this hid, to show again. */
	TArray<TWeakObjectPtr<USceneComponent>> HiddenChildren;
};

/**
 * Gameplay cue (execute) that spawns AZL_Disintegrate on its target. Execute it inside the ability's prediction window:
 * the owner plays it at once, everyone else when the cue arrives. The cue's RawMagnitude (ZLKitCue::Play's Radius) is the
 * travel time in seconds.
 */
UCLASS(Blueprintable)
class ZEROLOCK_API UZL_GCN_Disintegrate : public UGameplayCueNotify_Static
{
	GENERATED_BODY()

public:
	virtual bool OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Disintegrate")
	FZL_DisintegrateSettings Settings;
};
