// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZL_GlitchBlocks.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;

UENUM(BlueprintType)
enum class EZL_GlitchShape : uint8
{
	/** Blocks inside a sphere of Radius. */
	Sphere,
	/** Blocks on a flat ring at Radius (ground areas). */
	Ring,
	/** Blocks in a body-sized column (on a hero). */
	Column,
	/** Blocks fly out from the centre to Radius over the life. */
	Burst,
	/**
	 * A glitching ground disc of Radius (ground zones): flat tiles flickering over the whole floor, a scanline band
	 * sweeping across it, and a low flickering wall of blocks on the edge (FloorEdgeShare of the blocks).
	 */
	Floor
};

/** Settings for the procedural glitch effect (AZL_GlitchBlocks). Part of every hero kit cue visual. */
USTRUCT(BlueprintType)
struct ZEROLOCK_API FZL_GlitchBlocksSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled"))
	EZL_GlitchShape Shape = EZL_GlitchShape::Sphere;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled", ClampMin = "1", ClampMax = "500"))
	int32 Count = 24;

	/** cm. Ring/Sphere/Burst size; scaled by the cue radius when the visual scales with radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled"))
	float Radius = 120.f;

	/** cm. Positions snap to this grid and blocks are this big. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled"))
	float BlockSize = 12.f;

	/** 0..1: share of blocks drawn as long thin horizontal slices (scanline tears). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled", ClampMin = "0", ClampMax = "1"))
	float SliceChance = 0.35f;

	/** Seconds. 0 = until removed (loops). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled"))
	float Lifetime = 0.5f;

	/** Re-shuffles per second (stepped, not smooth: that's the glitch). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled"))
	float StepRate = 18.f;

	/** 0..1: share of blocks moved each step. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled", ClampMin = "0", ClampMax = "1"))
	float Churn = 0.4f;

	/** cm up from the cue location. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled"))
	float UpOffset = 0.f;

	/** Unlit additive block material (M_Glitch_Block / instances); empty = the engine default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled"))
	TObjectPtr<UMaterialInterface> Material;

	/** Optional second material, used for SecondShare of the blocks (e.g. magenta next to cyan). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled"))
	TObjectPtr<UMaterialInterface> SecondMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled", ClampMin = "0", ClampMax = "1"))
	float SecondShare = 0.3f;

	/** Floor: 0..1 share of the blocks on the edge wall; the rest tile the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled", ClampMin = "0", ClampMax = "1"))
	float FloorEdgeShare = 0.25f;

	/** Floor: 0..1 share of the floor tiles that ride the sweeping scanline band. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled", ClampMin = "0", ClampMax = "1"))
	float FloorScanShare = 0.2f;

	/** Floor: seconds for the scanline band to cross the disc once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bEnabled", ClampMin = "0.1"))
	float FloorScanTime = 1.2f;
};

/**
 * Procedural glitch effect: cubes and thin slices on a grid that flicker and jump in steps. Local only (spawned by cue
 * notifies on each machine, never replicated). Two instanced mesh components (Material / SecondMaterial). Shrinks out over
 * the last 30% of Lifetime; with Lifetime 0 it runs until Stop() (blocks then collapse over 0.15 s).
 */
UCLASS(NotBlueprintable)
class ZEROLOCK_API AZL_GlitchBlocks : public AActor
{
	GENERATED_BODY()

public:
	AZL_GlitchBlocks();

	/** Spawns one at Location (attached to AttachTo if set, keeping the world transform). RadiusScale multiplies Radius. */
	static AZL_GlitchBlocks* SpawnGlitch(UWorld* World, const FZL_GlitchBlocksSettings& Settings, const FVector& Location,
		const FRotator& Rotation, USceneComponent* AttachTo = nullptr, float RadiusScale = 1.f);

	/** Loops: collapse and destroy. */
	void Stop();

	virtual void Tick(float DeltaSeconds) override;

private:
	void Init(const FZL_GlitchBlocksSettings& InSettings, float RadiusScale);
	void Shuffle(int32 Index, float LifeAlpha);
	FTransform MakeBlock(float LifeAlpha) const;
	FTransform MakeFloorBlock(int32 Index) const;
	void Apply();

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> BlocksA;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> BlocksB;

	FZL_GlitchBlocksSettings Settings;
	float Radius = 100.f;
	float Age = 0.f;
	float StepAccumulator = 0.f;
	float StopAge = -1.f;

	struct FBlock
	{
		FTransform Transform;
		bool bSecond = false;
	};
	TArray<FBlock> Blocks;
	FRandomStream Random;
};
