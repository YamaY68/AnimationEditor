#include "PosePlayer.h"
#include"PoseBlender.h"

void PosePlayer::Reset(const Skeleton& skeleton)
{
	//バインドポーズを表示する
	currentPose_ = skeleton.CreateBindPose();
	targetPose_ = skeleton.CreateBindPose();
	finalPose_ = skeleton.CreateBindPose();
	dirty_ = true;
}

void PosePlayer::Update(const Skeleton& skeleton, const EditorState& state, bool forceResample)
{
	if (const AnimationClip* clip = state.GetActiveClip())
	{
		//姿勢を決める条件
		const SampleInputs inputs = {
			state.currentClipIndex,
			state.playback.time,
			state.blend.enabled,
			state.blend.targetClipIndex,
			state.blend.weight };

		//条件が変わったときだけ計算し直す
		//(何も変わっていないのに毎フレーム計算し直すと、オートキーOFFでいじった姿勢が元に戻ってしまう)
		const bool needResample = forceResample || dirty_ || state.playback.isPlaying
			|| !(inputs == lastInputs_);
		if (needResample)
		{
			Sample(skeleton, state, *clip);
			lastInputs_ = inputs;
			dirty_ = false;
		}
	}

	//姿勢 → 各ボーンのワールド行列
	skeleton.ComputeWorldMatrices(finalPose_, worldMatrices_);
}

void PosePlayer::Sample(const Skeleton& skeleton, const EditorState& state, const AnimationClip& clip)
{
	const float time = state.playback.time;

	//今のクリップの姿勢(キーの無いボーンはバインドポーズのまま)
	currentPose_ = skeleton.CreateBindPose();
	clip.Sample(time, skeleton, currentPose_);

	//ブレンドが有効なら、ブレンド先の姿勢と混ぜる
	const BlendState& blend = state.blend;
	if (blend.enabled && state.IsValidClipIndex(blend.targetClipIndex))
	{
		targetPose_ = skeleton.CreateBindPose();
		state.clips[blend.targetClipIndex].Sample(time, skeleton, targetPose_);
		PoseBlender::Blend(currentPose_, targetPose_, blend.weight, finalPose_);
	}
	else
	{
		finalPose_ = currentPose_;
	}
}
