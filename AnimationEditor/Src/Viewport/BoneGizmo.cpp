#include "BoneGizmo.h"
#include<DxLib.h>
#include<imgui.h>
#include<ImGuizmo.h>
#include<cstdio>
#include"../Animation/TwoBoneIK.h"

using namespace DirectX;

namespace
{
	//---------- 画面の左上に出す文字 ----------
	constexpr float kStatusTextX = 10.0f;			//文字の左端
	constexpr float kStatusTextOffsetY = 8.0f;		//モードの表示の、メニューバーからの下がり具合
	constexpr float kIKErrorTextOffsetY = 26.0f;	//IKのエラーの表示の、メニューバーからの下がり具合
	constexpr ImU32 kStatusTextColor = IM_COL32(255, 255, 255, 200);	//モードの表示の色
	constexpr ImU32 kIKErrorTextColor = IM_COL32(255, 120, 120, 255);	//IKのエラーの表示の色

	//ギズモで動かしたワールド行列を、ボーンのローカル行列に戻す
	//World = Local × ParentWorld なので、Local = World × ParentWorldの逆行列
	XMMATRIX WorldToLocal(const XMFLOAT4X4& world, const Skeleton& skeleton,
		const std::vector<XMFLOAT4X4>& worldMatrices, int boneIndex)
	{
		XMMATRIX local = XMLoadFloat4x4(&world);
		const int parent = skeleton.GetBone(boneIndex).parentIndex_;
		if (parent >= 0)
		{
			const XMMATRIX parentWorld = XMLoadFloat4x4(&worldMatrices[parent]);
			local = XMMatrixMultiply(local, XMMatrixInverse(nullptr, parentWorld));
		}
		return local;
	}

	//行列から回転だけを取り出す
	XMFLOAT4 GetRotation(const XMFLOAT4X4& m)
	{
		XMFLOAT4 out = { 0.0f, 0.0f, 0.0f, 1.0f };
		XMVECTOR s, r, t;
		if (XMMatrixDecompose(&s, &r, &t, XMLoadFloat4x4(&m)))
		{
			XMStoreFloat4(&out, XMQuaternionNormalize(r));
		}
		return out;
	}
}

std::vector<int> BoneGizmo::Draw(const Skeleton& skeleton, const std::vector<XMFLOAT4X4>& worldMatrices,
	Pose& inOutPose, int boneIndex, const XMFLOAT3* pinnedPole)
{
	drawn_ = false;
	DrawStatus();
	if (!CanDraw(skeleton, worldMatrices, inOutPose, boneIndex)) return {};

	SetupImGuizmo();

	//ギズモを出す位置と向き(IKのときは、自分で持っている目標やポールの位置)
	XMFLOAT4X4 gizmoMatrix = worldMatrices[boneIndex];
	if (operation_ == Operation::IK)
	{
		SyncIKTargets(skeleton, worldMatrices, boneIndex, pinnedPole);
		gizmoMatrix = MakeIKGizmoMatrix();
	}

	//ギズモを描く(ドラッグされていなければ、何も書き換えない)
	//DxLibのカメラ行列は、DirectXMathと同じ並び(4行目が平行移動)なので、そのまま渡せる
	const MATRIX view = GetCameraViewMatrix();
	const MATRIX proj = GetCameraProjectionMatrix();
	drawn_ = true;
	if (!ImGuizmo::Manipulate(&view.m[0][0], &proj.m[0][0], GetImGuizmoOperation(), GetImGuizmoMode(), &gizmoMatrix.m[0][0]))
	{
		return {};
	}

	//ドラッグされたら、操作に応じて姿勢を書き換える
	switch (operation_)
	{
	case Operation::Translate: return ApplyTranslate(gizmoMatrix, skeleton, worldMatrices, inOutPose, boneIndex);
	case Operation::Rotate:    return ApplyRotate(gizmoMatrix, skeleton, worldMatrices, inOutPose, boneIndex);
	case Operation::IK:        return ApplyIK(gizmoMatrix, skeleton, worldMatrices, inOutPose, boneIndex);
	}
	return {};
}

bool BoneGizmo::CanDraw(const Skeleton& skeleton, const std::vector<XMFLOAT4X4>& worldMatrices,
	const Pose& pose, int boneIndex) const
{
	if (boneIndex < 0
		|| boneIndex >= static_cast<int>(worldMatrices.size())
		|| boneIndex >= static_cast<int>(pose.GetBoneCount()))
	{
		return false;
	}

	//IKで、選んだボーンからチェーンが作れないときは、ギズモを出さずに理由を表示する
	if (operation_ == Operation::IK)
	{
		int rootBone = -1;
		int midBone = -1;
		if (!TwoBoneIK::FindChain(skeleton, boneIndex, rootBone, midBone))
		{
			const ImVec2 pos(kStatusTextX, ImGui::GetFrameHeight() + kIKErrorTextOffsetY);
			ImGui::GetBackgroundDrawList()->AddText(pos, kIKErrorTextColor, "IK: Select an end bone (hand, foot, etc.)");
			return false;
		}
	}
	return true;
}

void BoneGizmo::SetupImGuizmo(void)
{
	//画面全体を対象にし、3Dの上・ImGuiのウィンドウの下に描く
	const ImGuiIO& io = ImGui::GetIO();
	ImGuizmo::SetOrthographic(false);
	ImGuizmo::SetDrawlist(ImGui::GetBackgroundDrawList());
	ImGuizmo::SetRect(0.0f, 0.0f, io.DisplaySize.x, io.DisplaySize.y);

	//ImGuiのウィンドウの上や、スライダーなどを操作中のときはギズモを使わない
	//(io.WantCaptureMouseはImGuizmo自身が軸に乗ったときにもtrueにするので、判定には使わない)
	const bool overUI = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemActive();
	ImGuizmo::Enable(ImGuizmo::IsUsing() || !overUI);
}

void BoneGizmo::SyncIKTargets(const Skeleton& skeleton, const std::vector<XMFLOAT4X4>& worldMatrices,
	int boneIndex, const XMFLOAT3* pinnedPole)
{
	//ドラッグ中は、動かした値を使い続ける
	if (ImGuizmo::IsUsing()) return;

	//ドラッグしていない間は、今の姿勢に合わせ直す
	const XMFLOAT4X4& world = worldMatrices[boneIndex];
	ikTargetPosition_ = { world._41, world._42, world._43 };
	ikTargetRotation_ = GetRotation(world);

	//ポールは、ピンに固定されていればその位置、無ければ今の曲がる向きから求める
	if (pinnedPole != nullptr)
	{
		ikPolePosition_ = *pinnedPole;
	}
	else
	{
		TwoBoneIK::ComputeDefaultPole(skeleton, worldMatrices, boneIndex, ikPolePosition_);
	}
}

XMFLOAT4X4 BoneGizmo::MakeIKGizmoMatrix(void) const
{
	XMMATRIX target;
	if (ikMode_ == IKMode::Pole)
	{
		//ポールは位置だけ
		target = XMMatrixTranslation(ikPolePosition_.x, ikPolePosition_.y, ikPolePosition_.z);
	}
	else
	{
		target = XMMatrixRotationQuaternion(XMLoadFloat4(&ikTargetRotation_))
			* XMMatrixTranslation(ikTargetPosition_.x, ikTargetPosition_.y, ikTargetPosition_.z);
	}
	XMFLOAT4X4 out;
	XMStoreFloat4x4(&out, target);
	return out;
}

ImGuizmo::OPERATION BoneGizmo::GetImGuizmoOperation(void) const
{
	const bool rotating = (operation_ == Operation::Rotate) || (operation_ == Operation::IK && ikMode_ == IKMode::Rotate);
	return rotating ? ImGuizmo::ROTATE : ImGuizmo::TRANSLATE;
}

ImGuizmo::MODE BoneGizmo::GetImGuizmoMode(void) const
{
	//IKの移動とポールは、ワールドの軸で動かす(それ以外は設定に従う)
	const bool ikMove = (operation_ == Operation::IK && ikMode_ != IKMode::Rotate);
	const bool useLocal = (space_ == Space::Local) && !ikMove;
	return useLocal ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
}

std::vector<int> BoneGizmo::ApplyTranslate(const XMFLOAT4X4& gizmoMatrix, const Skeleton& skeleton,
	const std::vector<XMFLOAT4X4>& worldMatrices, Pose& inOutPose, int boneIndex) const
{
	//平行移動だけを書き換える
	//(回転・スケールまで行列から分解し直すと、計算の誤差が少しずつたまるため)
	XMFLOAT4X4 local;
	XMStoreFloat4x4(&local, WorldToLocal(gizmoMatrix, skeleton, worldMatrices, boneIndex));
	inOutPose[boneIndex].translation_ = { local._41, local._42, local._43 };
	return { boneIndex };
}

std::vector<int> BoneGizmo::ApplyRotate(const XMFLOAT4X4& gizmoMatrix, const Skeleton& skeleton,
	const std::vector<XMFLOAT4X4>& worldMatrices, Pose& inOutPose, int boneIndex) const
{
	//ローカル行列を分解して、回転だけを書き換える(移動・スケールはそのまま)
	XMVECTOR s, r, t;
	if (!XMMatrixDecompose(&s, &r, &t, WorldToLocal(gizmoMatrix, skeleton, worldMatrices, boneIndex))) return {};

	XMStoreFloat4(&inOutPose[boneIndex].rotation_, XMQuaternionNormalize(r));
	return { boneIndex };
}

std::vector<int> BoneGizmo::ApplyIK(const XMFLOAT4X4& gizmoMatrix, const Skeleton& skeleton,
	const std::vector<XMFLOAT4X4>& worldMatrices, Pose& inOutPose, int boneIndex)
{
	//動かしたもの(目標の位置・向き、またはポールの位置)を更新する
	//(IK移動では向きは変わらず、IK回転では位置は変わらない。ポールでは先端はその場のまま)
	if (ikMode_ == IKMode::Pole)
	{
		ikPolePosition_ = { gizmoMatrix._41, gizmoMatrix._42, gizmoMatrix._43 };
	}
	else
	{
		ikTargetPosition_ = { gizmoMatrix._41, gizmoMatrix._42, gizmoMatrix._43 };
		ikTargetRotation_ = GetRotation(gizmoMatrix);
	}

	//先端が目標に届くように解き直す(根元・中間・先端の3本が書き換わる)
	int rootBone = -1;
	int midBone = -1;
	if (!TwoBoneIK::Solve(skeleton, worldMatrices, boneIndex,
		ikTargetPosition_, ikTargetRotation_, inOutPose, rootBone, midBone, &ikPolePosition_))
	{
		return {};
	}
	return { rootBone, midBone, boneIndex };
}

void BoneGizmo::SetOperation(Operation op)
{
	//IKに入るときは、位置を動かすところから始める
	if (op == Operation::IK && operation_ != Operation::IK)
	{
		ikMode_ = IKMode::Move;
	}
	operation_ = op;
}

void BoneGizmo::ToggleOperation(void)
{
	switch (operation_)
	{
	case Operation::Translate: operation_ = Operation::Rotate;    break;
	case Operation::Rotate:    operation_ = Operation::Translate; break;
	case Operation::IK:	//IKの中で 移動 → 回転 → ポール と切り替える
		switch (ikMode_)
		{
		case IKMode::Move:   ikMode_ = IKMode::Rotate; break;
		case IKMode::Rotate: ikMode_ = IKMode::Pole;   break;
		case IKMode::Pole:   ikMode_ = IKMode::Move;   break;
		}
		break;
	}
}

bool BoneGizmo::IsHovered(void) const
{
	return drawn_ && ImGuizmo::IsOver();
}

bool BoneGizmo::IsUsing(void) const
{
	return drawn_ && ImGuizmo::IsUsing();
}

void BoneGizmo::DrawStatus(void) const
{
	const char* opName = "Move";
	if (operation_ == Operation::Rotate) opName = "Rotate";
	if (operation_ == Operation::IK)
	{
		switch (ikMode_)
		{
		case IKMode::Move:   opName = "IK Move";   break;
		case IKMode::Rotate: opName = "IK Rotate"; break;
		case IKMode::Pole:   opName = "IK Pole";   break;
		}
	}
	const char* spaceName = (space_ == Space::Local) ? "Local" : "World";

	char text[192];
	std::snprintf(text, sizeof(text),
		"Gizmo: %s / %s   (W:Move  E:Rotate  I:IK  X:Local/World  RightClick:Switch  Tab:Help)", opName, spaceName);
	//メニューバーのすぐ下に表示する
	const ImVec2 pos(kStatusTextX, ImGui::GetFrameHeight() + kStatusTextOffsetY);
	ImGui::GetBackgroundDrawList()->AddText(pos, kStatusTextColor, text);

}