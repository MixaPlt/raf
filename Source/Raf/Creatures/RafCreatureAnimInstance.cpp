#include "RafCreatureAnimInstance.h"

#include "Raf.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

FAnimInstanceProxy* URafCreatureAnimInstance::CreateAnimInstanceProxy()
{
	return new FRafCreatureAnimInstanceProxy(this);
}

void FRafCreatureAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	const URafCreatureAnimInstance* Instance = CastChecked<URafCreatureAnimInstance>(InAnimInstance);
	SearchBend = Instance->SearchBend;
	SearchSwing = Instance->SearchSwing;
	MoveTimeMin = Instance->MoveTimeMin;
	MoveTimeMax = FMath::Max(Instance->MoveTimeMin, Instance->MoveTimeMax);
	HoldTimeMin = Instance->HoldTimeMin;
	HoldTimeMax = FMath::Max(Instance->HoldTimeMin, Instance->HoldTimeMax);
	TipLag = Instance->TipLag;
	TwitchAngle = Instance->TwitchAngle;
	TwitchRate = Instance->TwitchRate;
	BreathRate = Instance->BreathRate;
	BreathSwell = Instance->BreathSwell / 100.0f;
	BreathLift = Instance->BreathLift;

	TArray<FName> Roots;
	for (const FRafSearchingLimb& Setting : Instance->SearchingLimbs)
	{
		Roots.Add(Setting.FirstBone);
	}
	const USkeletalMeshComponent* Component = InAnimInstance->GetSkelMeshComponent();
	const USkeletalMesh* Mesh = Component ? Component->GetSkeletalMeshAsset() : nullptr;
	if (Mesh != LimbsMesh.Get() || Roots != LimbRoots || Instance->BreathingBone != BreathingBoneName)
	{
		LimbsMesh = Mesh;
		LimbRoots = MoveTemp(Roots);
		BreathingBoneName = Instance->BreathingBone;
		FindBones(Component);
	}
	for (FRafSearchingLimbState& Limb : Limbs)
	{
		Limb.Activity = Instance->SearchingLimbs[Limb.Setting].Activity;
	}
}

void FRafCreatureAnimInstanceProxy::FindBones(const USkeletalMeshComponent* Component)
{
	Limbs.Reset();
	BreathingBone = INDEX_NONE;
	const USkeletalMesh* Mesh = LimbsMesh.Get();
	if (!Mesh)
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
	for (int32 Setting = 0; Setting < LimbRoots.Num(); ++Setting)
	{
		FRafSearchingLimbState Limb;
		Limb.Setting = Setting;
		for (int32 Bone = Skeleton.FindBoneIndex(LimbRoots[Setting]); Bone != INDEX_NONE;)
		{
			Limb.Bones.Add(Bone);
			int32 Child = INDEX_NONE;
			int32 Children = 0;
			for (int32 Other = Bone + 1; Other < Skeleton.GetNum(); ++Other)
			{
				if (Skeleton.GetParentIndex(Other) == Bone)
				{
					Child = Other;
					++Children;
				}
			}
			Bone = Children == 1 ? Child : INDEX_NONE;
		}
		if (Limb.Bones.IsEmpty())
		{
			UE_LOG(LogRaf, Warning, TEXT("%s %s has no bone %s to search with"),
				RafMachineTag(Component->GetWorld()), *Mesh->GetName(), *LimbRoots[Setting].ToString());
			continue;
		}
		Limb.Bend.SetNumZeroed(Limb.Bones.Num());
		Limb.BendRate.SetNumZeroed(Limb.Bones.Num());
		Limb.Shown.SetNumZeroed(Limb.Bones.Num());
		Limb.TwitchSeed = Random.FRandRange(0.0f, 1000.0f);
		Limbs.Add(MoveTemp(Limb));
	}
	if (!BreathingBoneName.IsNone())
	{
		BreathingBone = Skeleton.FindBoneIndex(BreathingBoneName);
		if (BreathingBone == INDEX_NONE)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s %s has no bone %s to breathe with"),
				RafMachineTag(Component->GetWorld()), *Mesh->GetName(), *BreathingBoneName.ToString());
		}
		BreathSeed = Random.FRand();
	}
}

void FRafCreatureAnimInstanceProxy::Update(float DeltaSeconds)
{
	Time += DeltaSeconds;
	Breath = 0.5f - 0.5f * FMath::Cos(UE_TWO_PI * (BreathRate * Time + BreathSeed));
	for (FRafSearchingLimbState& Limb : Limbs)
	{
		Limb.NextGoalIn -= DeltaSeconds;
		if (Limb.NextGoalIn <= 0.0f)
		{
			// Somewhere else to try: a direction, how fast to get there, and how long to stay
			Limb.Goal = FVector2D(Random.FRandRange(-SearchBend, SearchBend), Random.FRandRange(-SearchSwing, SearchSwing));
			Limb.MoveTime = Random.FRandRange(MoveTimeMin, MoveTimeMax) / Limb.Activity;
			Limb.NextGoalIn = Limb.MoveTime + Random.FRandRange(HoldTimeMin, HoldTimeMax) / Limb.Activity;
		}
		const int32 Count = Limb.Bones.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// Each bone takes its share of the bend, and the further out it is, the later it follows. A critically
			// damped spring gets most of the way in twice its smoothing time.
			FMath::CriticallyDampedSmoothing(Limb.Bend[Index], Limb.BendRate[Index], Limb.Goal / Count,
				FVector2D::ZeroVector, DeltaSeconds, 0.5f * Limb.MoveTime + Index * TipLag / Limb.Activity);
			const float Noise = TwitchRate * Limb.Activity * Time + Limb.TwitchSeed + 17.0f * Index;
			const FVector2D Twitch(FMath::PerlinNoise1D(Noise), FMath::PerlinNoise1D(Noise + 101.0f));
			Limb.Shown[Index] = Limb.Bend[Index] + Twitch * (TwitchAngle * (Index + 1) / Count);
		}
	}
}

bool FRafCreatureAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	if (InRootNode != GetRootNode())
	{
		return true; // a linked layer's graph: the search goes on the whole pose, once
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (BreathingBone != INDEX_NONE)
	{
		const FCompactPoseBoneIndex Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(BreathingBone));
		if (Bone.IsValid())
		{
			// Thicker across its length, which the bones after it take on, and turned up a little
			FTransform& Transform = Output.Pose[Bone];
			const float Swell = 1.0f + BreathSwell * Breath;
			Transform.SetScale3D(Transform.GetScale3D() * FVector(1.0f, Swell, Swell));
			Transform.SetRotation(Transform.GetRotation()
				* FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(BreathLift * Breath)));
		}
	}
	for (const FRafSearchingLimbState& Limb : Limbs)
	{
		for (int32 Index = 0; Index < Limb.Bones.Num(); ++Index)
		{
			const FCompactPoseBoneIndex Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Limb.Bones[Index]));
			if (!Bone.IsValid())
			{
				continue; // not in this LOD
			}
			const FVector2D Angles = Limb.Shown[Index];
			const FQuat Turn = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Angles.X))
				* FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Angles.Y));
			FTransform& Transform = Output.Pose[Bone];
			Transform.SetRotation(Transform.GetRotation() * Turn);
		}
	}
	return true;
}
