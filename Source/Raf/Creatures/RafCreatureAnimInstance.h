#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "RafCreatureAnimInstance.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;

/** A limb that searches, as the anim blueprint names it */
USTRUCT(BlueprintType)
struct FRafSearchingLimb
{
	GENERATED_BODY()

	/** The limb's first bone: the limb is that bone and the bones after it, while each has one child */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search")
	FName FirstBone;

	/** How busy the limb is: at 2 it moves twice as fast, holds half as long and twitches twice as fast */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0.1", Units="Multiplier"))
	float Activity = 1.0f;
};

/** A searching limb as it moves now */
struct FRafSearchingLimbState
{
	/** Its bones in the mesh, root first */
	TArray<int32> Bones;

	/** Which of the anim instance's searching limbs it is, and how busy that one is */
	int32 Setting = 0;
	float Activity = 1.0f;

	/** Where it reaches for now, in degrees: bent in its own plane, and across it */
	FVector2D Goal = FVector2D::ZeroVector;

	/** Each bone's bend, how fast that changes, and the bend shown, twitch included */
	TArray<FVector2D> Bend, BendRate, Shown;

	/** Seconds until it reaches somewhere else, and how long it takes to get there */
	float NextGoalIn = 0.0f;
	float MoveTime = 0.5f;

	/** Where its twitch starts in the noise, so limbs twitch apart */
	float TwitchSeed = 0.0f;
};

/** Runs the anim graph, then bends the searching limbs. Updates and evaluates on worker threads. */
class FRafCreatureAnimInstanceProxy : public FAnimInstanceProxy
{
public:
	FRafCreatureAnimInstanceProxy() = default;
	explicit FRafCreatureAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;

private:
	/** Finds the searching limbs' and the breathing bone's bones in the mesh */
	void FindBones(const USkeletalMeshComponent* Component);

	/** The anim instance's tunables, copied before each update */
	float SearchBend = 0.0f;
	float SearchSwing = 0.0f;
	float MoveTimeMin = 0.0f;
	float MoveTimeMax = 0.0f;
	float HoldTimeMin = 0.0f;
	float HoldTimeMax = 0.0f;
	float TipLag = 0.0f;
	float TwitchAngle = 0.0f;
	float TwitchRate = 0.0f;
	float BreathRate = 0.0f;
	float BreathSwell = 0.0f;
	float BreathLift = 0.0f;

	TArray<FRafSearchingLimbState> Limbs;
	int32 BreathingBone = INDEX_NONE;

	/** What the bones were found from: found again when any changes, as in the anim blueprint's editor */
	TArray<FName> LimbRoots;
	FName BreathingBoneName;
	TWeakObjectPtr<const USkeletalMesh> LimbsMesh;

	float Time = 0.0f;

	/** How far into a breath the creature is, from 0 (out) to 1 (in) */
	float Breath = 0.0f;
	float BreathSeed = 0.0f;
	FRandomStream Random{FMath::Rand()};
};

/**
 *  A creature's animation: the anim graph's pose, with searching limbs and breathing on top. Each searching limb, such
 *  as a feeler trying to find a host, reaches for a random direction, holds it a moment while it twitches, then tries
 *  another; its tip trails its root. The breathing bone swells and lifts slowly. It only shows: every machine runs its
 *  own, and nothing replicates.
 */
UCLASS(abstract)
class URafCreatureAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:

	/** The limbs that search */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search")
	TArray<FRafSearchingLimb> SearchingLimbs;

	/** How far a searching limb bends from rest at most, in its own plane (about each bone's Z) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0", Units="Degrees"))
	float SearchBend = 35.0f;

	/** How far a searching limb bends from rest at most, across its own plane (about each bone's Y) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0", Units="Degrees"))
	float SearchSwing = 25.0f;

	/** The shortest time a limb takes to reach a new direction */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0.05", Units="Seconds"))
	float MoveTimeMin = 0.2f;

	/** The longest time a limb takes to reach a new direction */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0.05", Units="Seconds"))
	float MoveTimeMax = 0.9f;

	/** The shortest time a limb holds a direction before it tries another */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0", Units="Seconds"))
	float HoldTimeMin = 0.1f;

	/** The longest time a limb holds a direction before it tries another */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0", Units="Seconds"))
	float HoldTimeMax = 1.2f;

	/** How much later each bone along a limb follows the one before, so the tip trails */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0", Units="Seconds"))
	float TipLag = 0.05f;

	/** How far a limb's last bone twitches at most; the bones before it twitch less */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0", Units="Degrees"))
	float TwitchAngle = 4.0f;

	/** How fast the limbs twitch */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Search", meta=(ClampMin="0", Units="Hertz"))
	float TwitchRate = 3.0f;

	/** The bone that breathes, such as the abdomen's first; the bones after it swell and lift with it. None for no breathing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Breathing")
	FName BreathingBone;

	/** Breaths a second */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Breathing", meta=(ClampMin="0", Units="Hertz"))
	float BreathRate = 0.5f;

	/** How much thicker the breathing bone gets when breathing in, across its length */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Breathing", meta=(ClampMin="0", Units="Percent"))
	float BreathSwell = 8.0f;

	/** How far the breathing bone turns when breathing in, in its own plane (about its Z) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Breathing", meta=(Units="Degrees"))
	float BreathLift = 3.0f;

protected:

	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
