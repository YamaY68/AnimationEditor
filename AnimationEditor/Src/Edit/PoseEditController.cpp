#include "PoseEditController.h"
#include<imgui.h>
#include"PoseEdit.h"
#include"../Animation/TwoBoneIK.h"

bool PoseEditController::Update(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
	Pose& inOutPose, EditorState& state, int gizmoBone, bool poseEditedByInspector)
{
	//ギズモで動かしたボーンにキーを打つ(IKのときは、根元・中間・先端の3本が書き換わる)
	const std::vector<int> gizmoEdited = DrawGizmo(skeleton, worldMatrices, inOutPose, gizmoBone);
	bool keyEdited = KeyChangedBones(gizmoEdited, inOutPose, skeleton, state);
	if (!gizmoEdited.empty())
	{
		MovePinWithGizmo(gizmoBone);
	}

	//姿勢をいじったら、ピン留めした先端がその場に残るように解き直し、書き換わったボーンにもキーを打つ
	const bool poseEdited = poseEditedByInspector || !gizmoEdited.empty();
	if (poseEdited && !pins_.IsEmpty())
	{
		keyEdited |= KeyChangedBones(pins_.Apply(skeleton, inOutPose), inOutPose, skeleton, state);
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
