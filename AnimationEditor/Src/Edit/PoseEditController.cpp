#include "PoseEditController.h"
#include<imgui.h>
#include"PoseEdit.h"
#include"../Animation/TwoBoneIK.h"
#include"../Common/EditorConstants.h"

bool PoseEditController::Update(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
	Pose& inOutPose, EditorState& state, int gizmoBone, bool poseEditedByInspector)
{
	//ギズモで動かしたボーンにキーを打つ(IKのときは、根元・中間・先端の3本が書き換わる)
	//IKで一緒に動いた根元・中間は、選んでいるボーンと同じ範囲だけ直すようにしてから打つ
	const std::vector<int> gizmoEdited = DrawGizmo(skeleton, worldMatrices, inOutPose, gizmoBone);
	LimitToEditRange(gizmoEdited, state.selectedBoneIndex, state);
	bool keyEdited = KeyChangedBones(gizmoEdited, inOutPose, skeleton, state);
	if (!gizmoEdited.empty())
	{
		MovePinWithGizmo(gizmoBone);
	}

	//姿勢をいじったら、ピン留めした先端がその場に残るように解き直し、書き換わったボーンにもキーを打つ
	//(解き直したボーンも、選んでいるボーンと同じ範囲だけ直すようにしてから打つ)
	const bool poseEdited = poseEditedByInspector || !gizmoEdited.empty();
	if (poseEdited && !pins_.IsEmpty())
	{
		const std::vector<int> pinnedBones = pins_.Apply(skeleton, inOutPose);
		LimitToEditRange(pinnedBones, state.selectedBoneIndex, state);
		keyEdited |= KeyChangedBones(pinnedBones, inOutPose, skeleton, state);
	}

	FinishEdit(state, poseEdited);
	return keyEdited;
}

void PoseEditController::SyncClip(int currentClipIndex)
{
	//クリップが替わったら、ピンを外す(前のクリップの姿勢で置いたピンなので)
	if (currentClipIndex == pinnedClipIndex_) return;
	pins_.Clear();
	pinnedClipIndex_ = currentClipIndex;
}

void PoseEditController::TogglePin(const Skeleton& skeleton, int boneIndex, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices)
{
	//IKのチェーン(先端 → 中間 → 根元)が作れるボーンだけピン留めできる
	int rootBone = -1;
	int midBone = -1;
	if (!TwoBoneIK::FindChain(skeleton, boneIndex, rootBone, midBone)) return;
	pins_.Toggle(boneIndex, worldMatrices);
}

const DirectX::XMFLOAT3* PoseEditController::GetDisplayPolePosition(void) const
{
	return gizmo_.IsIKActive() ? &gizmo_.GetIKPolePosition() : nullptr;
}

std::vector<int> PoseEditController::DrawGizmo(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
	Pose& inOutPose, int gizmoBone)
{
	//ピンにポールが固定されていれば、ギズモもその位置を使う
	const IKPin* pin = pins_.Find(gizmoBone);
	const DirectX::XMFLOAT3* pinnedPole = (pin != nullptr && pin->hasPole) ? &pin->polePosition : nullptr;
	return gizmo_.Draw(skeleton, worldMatrices, inOutPose, gizmoBone, pinnedPole);
}

bool PoseEditController::KeyChangedBones(const std::vector<int>& bones, const Pose& pose, const Skeleton& skeleton, EditorState& state)
{
	bool keyEdited = false;
	for (int bone : bones)
	{
		//オートキーがONなら、修正分のキーを打つ
		if (PoseEdit::OnPoseChanged(pose[bone], bone, skeleton, state))
		{
			keyEdited = true;
		}
	}
	return keyEdited;
}

void PoseEditController::MovePinWithGizmo(int gizmoBone)
{
	//IKで動かしたのがピン留めした先端のときだけ
	if (gizmo_.GetOperation() != BoneGizmo::Operation::IK || !pins_.Has(gizmoBone)) return;

	if (gizmo_.GetIKMode() == BoneGizmo::IKMode::Pole)
	{
		pins_.SetPole(gizmoBone, gizmo_.GetIKPolePosition());
	}
	else
	{
		pins_.Set(gizmoBone, gizmo_.GetIKTargetPosition(), gizmo_.GetIKTargetRotation());
	}
}

void PoseEditController::LimitToEditRange(const std::vector<int>& bones, int editedBone, EditorState& state) const
{
	//キーを打たない(オートキーOFF)ときは、範囲もそろえない
	AnimationClip* clip = state.GetActiveClip();
	if (!state.autoKey || clip == nullptr || editedBone < 0 || bones.empty()) return;

	//選んでいるボーンの編集の範囲(今の時刻の前後のキー)
	//どちらも無ければ、アニメーション全体を直しているので、そろえるものは無い
	const float time = state.playback.time;
	const std::optional<float> rangeStart = clip->FindPrevOffsetKeyTime(editedBone, time);
	const std::optional<float> rangeEnd = clip->FindNextOffsetKeyTime(editedBone, time);
	if (!rangeStart && !rangeEnd) return;

	//クリップを書き換えるので、先にUndoの履歴を積む
	PoseEdit::RecordUndoOnce(state);

	const float eps = EditorConst::kKeyTimeEpsilon;
	for (int bone : bones)
	{
		if (bone == editedBone) continue;

		//範囲の端より内側に、そのボーンのキーがまだ無ければ、端に今の修正分を残す
		if (rangeStart)
		{
			const std::optional<float> prev = clip->FindPrevOffsetKeyTime(bone, time);
			if (!prev || *prev < *rangeStart - eps) clip->KeepOffsetAt(bone, *rangeStart);
		}
		if (rangeEnd)
		{
			const std::optional<float> next = clip->FindNextOffsetKeyTime(bone, time);
			if (!next || *next > *rangeEnd + eps) clip->KeepOffsetAt(bone, *rangeEnd);
		}
	}
}

void PoseEditController::FinishEdit(EditorState& state, bool poseEdited)
{
	//ドラッグが終わったら、次の編集で新しくUndoの履歴を積めるようにする
	//(ドラッグ1回につき、Undoの履歴を1つにするため)
	if (!ImGui::IsAnyItemActive() && !gizmo_.IsUsing())
	{
		state.editRecorded = false;
	}

	//姿勢をいじったら再生を止める(再生中だと次のフレームで上書きされるため)
	if (poseEdited)
	{
		state.playback.isPlaying = false;
	}
}
