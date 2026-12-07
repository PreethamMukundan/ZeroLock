// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "GAS/BaseGameplayAbility.h"
#include "HeroKit/ZL_KitCue.h"
#include "Patch/ZL_Patch_HeroCopy.h"
#include "ZL_Patch_Rollback.generated.h"

class UAnimMontage;

class UZL_Patch_Rollback;

/**
 * Rollback's echo (League's Ekko-style shadow): a glitchy copy of Patch standing where Rollback would take him right now
 * (RewindTime back). The server spawns one per Patch (replicated, always relevant) and every player sees it, enemies
 * included, so they know where he'll rewind to. Machines that run the ability (owner, server) place it from the ability's
 * own history (exactly where the cast goes); everyone else records Patch's replicated location itself every
 * SampleInterval and shows the sample RewindTime old. Hidden while Rollback is on cooldown (the cooldown tag, replicated
 * to everyone), while Patch is dead, before there is any history, and for other players while Patch's mesh is hidden
 * (stealth). It jumps sideways by JitterDistance on some steps and blinks out on others.
 */
UCLASS()
class ZEROLOCK_API AZL_Patch_RollbackEcho : public AZL_Patch_HeroCopy
{
	GENERATED_BODY()

public:
	AZL_Patch_RollbackEcho();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: the rewind settings the other machines' own recording uses (the level can change RewindTime). */
	void SetRewind(float InRewindTime, float InSampleInterval);

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Echo")
	float StepRate = 14.0f;

	/** 0..1 chance per step to jump sideways. */
	UPROPERTY(EditDefaultsOnly, Category = "Echo")
	float JitterChance = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Echo")
	float JitterDistance = 18.0f;

	/** 0..1 chance per step to blink out. */
	UPROPERTY(EditDefaultsOnly, Category = "Echo")
	float BlinkChance = 0.08f;

	virtual bool GetCopyTransform(float DeltaSeconds, FTransform& OutTransform) override;

private:
	/** Where a cast would go right now, from the ability (owner, server) or this machine's own recording. */
	bool GetTarget(float DeltaSeconds, FTransform& OutTransform);
	UZL_Patch_Rollback* FindRollback();

	UPROPERTY(Replicated)
	float RewindTime = 3.0f;

	UPROPERTY(Replicated)
	float SampleInterval = 0.1f;

	struct FSample
	{
		double Time = 0.0;
		FTransform Transform;
	};
	TArray<FSample> History;
	double LastSampleTime = -1.0;

	TWeakObjectPtr<UZL_Patch_Rollback> Rollback;
	float StepAccumulator = 0.0f;
	FVector Jitter = FVector::ZeroVector;
	bool bBlink = false;
};

/**
 * Patch's Rollback (Tracer's Recall). While granted, the owner's machine and the server each record Patch's location and
 * health every SampleInterval for RewindTime. On cast the recorded path from now back to RewindTime ago (the oldest sample
 * if there isn't that much history yet) becomes a spline (RecallPath) and Patch travels it backwards over RecallDuration:
 * rooted (no own movement) and Untouchable, the owner latching a RequestSafeTeleport to the next spot on the spline every
 * frame (predicted through the Mover input; the server takes the client's). When he arrives the server heals back the
 * health lost since the cast's target time (if any, capped at MaxHeal). The history keeps recording through casts and
 * clears on death. DepartCue at the start, ArriveCue at the end. The owner also sees EchoClass at the rewind spot.
 */
UCLASS()
class ZEROLOCK_API UZL_Patch_Rollback : public UBaseGameplayAbility
{
	GENERATED_BODY()

public:
	UZL_Patch_Rollback();

	virtual void OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;
	virtual void OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/** Where a cast right now would put Patch (actor transform). False without history. */
	bool GetRewindTarget(FTransform& OutTransform) const;

	float GetRewindTime() const { return RewindTime.GetValueAtLevel(GetAbilityLevel()); }

	/** The path of the recall in progress (world space, from where the cast started to the arrival), else null. For FX. */
	const class USplineComponent* GetRecallPath() const { return bRecalling ? RecallPath.Get() : nullptr; }

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	/** Cast animation. Empty: the hero's DeadlockAnimSet->AbilityMontages[CastMontageKey]. */
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UAnimMontage> CastMontage;

	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	FName CastMontageKey = TEXT("Rollback");

protected:
	/** Everyone's indicator of the rewind spot (server spawns it, replicated). None = no indicator. */
	UPROPERTY(EditDefaultsOnly, Category = "Rollback")
	TSubclassOf<AZL_Patch_RollbackEcho> EchoClass;

	/** Seconds rewound. */
	UPROPERTY(EditDefaultsOnly, Category = "Rollback")
	FScalableFloat RewindTime = 3.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Rollback", meta = (ClampMin = "0.02"))
	float SampleInterval = 0.1f;

	/** Seconds the trip back along the path takes. */
	UPROPERTY(EditDefaultsOnly, Category = "Rollback", meta = (ClampMin = "0.05"))
	float RecallDuration = 1.25f;

	/** Optional: maps time (0..1) to the share of the path covered (0..1). None = even speed. */
	UPROPERTY(EditDefaultsOnly, Category = "Rollback")
	TObjectPtr<class UCurveFloat> RecallEase;

	/** Samples closer together than this are merged (standing still doesn't kink the spline). */
	UPROPERTY(EditDefaultsOnly, Category = "Rollback")
	float MinPointSpacing = 15.0f;

	/** Two samples further apart than this were a teleport (door, respawn...): the path stops there. */
	UPROPERTY(EditDefaultsOnly, Category = "Rollback")
	float MaxSampleGap = 800.0f;

	/** Most health given back; 0 = no heal. */
	UPROPERTY(EditDefaultsOnly, Category = "Rollback")
	FScalableFloat MaxHeal = 200.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue DepartCue;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue ArriveCue;

	/** Executed on Patch at the cast with Radius = RecallDuration (a UZL_GCN_Disintegrate: body to blocks, along the path, back). */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue TravelCue;

	/** Draws the recorded path on this machine at the cast. */
	UPROPERTY(EditDefaultsOnly, Category = "Debug")
	bool bDrawDebug = false;

private:
	struct FSample
	{
		double Time = 0.0;
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		float Health = 0.0f;
	};

	void Record();
	int32 FindSampleIndex(double Time) const;
	const FSample* FindSample(double Time) const;

	/** Fills RecallPath with From then the history back to StopIndex (newest first). */
	void BuildRecallPath(const FVector& From, int32 StopIndex);

	UFUNCTION()
	void OnRecallProgress(float Progress);

	UFUNCTION()
	void OnRecallFinished();

	void SpawnEcho(class AZeroLockCharacter* Hero);

	TArray<FSample> History;
	FTimerHandle RecordTimer;
	TWeakObjectPtr<AZL_Patch_RollbackEcho> Echo;

	UPROPERTY(Transient)
	TObjectPtr<class USplineComponent> RecallPath;

	bool bRecalling = false;
	float RecallHealth = 0.0f;
};
