#include "ViewportMouseInput.h"
#include<DxLib.h>
#include<imgui.h>
#include"BonePicker.h"

namespace
{
	constexpr float kBonePickRadiusPx = 12.0f;		//クリックで関節を選べる距離(画面上のピクセル)
	constexpr float kBoneLinePickRadiusPx = 6.0f;	//クリックでラインを選べる距離(画面上のピクセル)
}

void ViewportMouseInput::Update(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
	EditorState& state, BoneGizmo& gizmo, bool showBones, bool mouseOverUI)
{
	//ボーンを選べるのは、ボーンを表示していて、マウスがUIやギズモの上に無いときだけ
	const bool canPick = showBones && !mouseOverUI && !gizmo.IsHovered() && !gizmo.IsUsing();

	UpdateHoveredBone(skeleton, worldMatrices, canPick);
	SelectBoneOnClick(state, canPick);
	ToggleGizmoOnRightClick(state, gizmo, showBones, mouseOverUI);
}

void ViewportMouseInput::UpdateHoveredBone(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices, bool canPick)
{
	hoveredBone_ = -1;
	if (!canPick) return;

	int mouseX, mouseY;
	GetMousePoint(&mouseX, &mouseY);
	hoveredBone_ = BonePicker::Pick(skeleton, worldMatrices,
		static_cast<float>(mouseX), static_cast<float>(mouseY),
		kBonePickRadiusPx, kBoneLinePickRadiusPx);
}

void ViewportMouseInput::SelectBoneOnClick(EditorState& state, bool canPick) const
{
	if (!canPick || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;

	//カーソルが重なっているボーンを選ぶ(無ければ-1になり、選択が外れる)
	state.selectedBoneIndex = hoveredBone_;
}

void ViewportMouseInput::ToggleGizmoOnRightClick(const EditorState& state, BoneGizmo& gizmo, bool showBones, bool mouseOverUI) const
{
	//ボーンを選んでいない・UIを操作している・ギズモをドラッグ中なら何もしない
	if (!showBones || state.selectedBoneIndex < 0) return;
	if (mouseOverUI || gizmo.IsUsing()) return;
	if (!IsRightClickWithoutDrag()) return;

	gizmo.ToggleOperation();
}

bool ViewportMouseInput::IsRightClickWithoutDrag(void)
{
	//右ボタンを離した瞬間だけ判定する
	if (!ImGui::IsMouseReleased(ImGuiMouseButton_Right)) return false;

	//押してから離すまでにマウスが動いていたら、カメラの回転なので切り替えない
	//(MouseDragMaxDistanceSqr:押している間に動いた最大距離の2乗)
	const ImGuiIO& io = ImGui::GetIO();
	const float threshold = io.MouseDragThreshold;
	return io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] < threshold * threshold;
}
