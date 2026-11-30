#include "PoseEdit.h"

bool PoseEdit::OnPoseChanged(const Transform& trs, int boneIndex, const Skeleton& skeleton, EditorState& state)
{
	AnimationClip* clip = state.GetActiveClip();
	if (!state.autoKey || clip == nullptr) return false;

	RecordUndoOnce(state);
	clip->SetOffsetKey(boneIndex, state.playback.time, trs, skeleton);
	return true;
}

void PoseEdit::RecordUndoOnce(EditorState& state)
{
	if (state.editRecorded) return;
	state.RecordUndo();
	state.editRecorded = true;
}