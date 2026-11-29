#pragma once
#include<vector>
#include<DirectXMath.h>
#include"../Animation/Skeleton.h"
#include"../Edit/EditorState.h"
#include"BoneGizmo.h"

/// <summary>
/// 3Dビューの上でのマウス操作
/// ・カーソルが重なっているボーンを調べる(描画で色を変えるため)
/// ・左クリックで、そのボーンを選ぶ(何も無い所なら選択を外す)
/// ・右クリック(ドラッグせずに離す)で、ギズモの操作を切り替える
/// </summary>
class ViewportMouseInput
{
public:
	/// <summary>
	/// マウスの操作を反映する(毎フレーム、姿勢を求めたあとに呼ぶ)
	/// </summary>
	/// <param name="skeleton">ボーンの親子関係</param>
	/// <param name="worldMatrices">各ボーンのワールド行列(今の姿勢)</param>
	/// <param name="state">選択中のボーンを書き換える</param>
	/// <param name="gizmo">ギズモ(ギズモの上では選ばない・右クリックで切り替える)</param>
	/// <param name="showBones">ボーンを表示しているか(表示していないときは何もしない)</param>
	/// <param name="mouseOverUI">マウスがImGuiのウィンドウの上にあるか</param>
	void Update(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
		EditorState& state, BoneGizmo& gizmo, bool showBones, bool mouseOverUI);

	//カーソルが重なっているボーン(-1:なし)
	int GetHoveredBone(void)const { return hoveredBone_; }

private:
	//カーソルが重なっているボーンを求める(canPickがfalseなら、重なっていない扱いにする)
	void UpdateHoveredBone(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices, bool canPick);
	//左クリックで、カーソルが重なっているボーンを選ぶ
	void SelectBoneOnClick(EditorState& state, bool canPick)const;
	//右クリックで、ギズモの移動と回転(IK中はIK移動・IK回転・ポール)を切り替える
	void ToggleGizmoOnRightClick(const EditorState& state, BoneGizmo& gizmo, bool showBones, bool mouseOverUI)const;
	//右ボタンを、ドラッグせずに離したか(ドラッグしていたらカメラの回転なので、クリックとはみなさない)
	static bool IsRightClickWithoutDrag(void);

	int hoveredBone_ = -1;	//カーソルが重なっているボーン(-1:なし)
};
