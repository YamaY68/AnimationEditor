#include "ViewportRenderer.h"
#include<DxLib.h>
#include"../Animation/TwoBoneIK.h"

namespace
{
	//---------- グリッド ----------
	constexpr float kGridSize = 200.0f;		//グリッド全体の大きさ
	constexpr int kGridDivisions = 20;		//グリッドの分割数
	constexpr float kAxisLength = 10.0f;	//原点に描くXYZ軸の長さ

	//---------- ボーン表示 ----------
	constexpr float kSelectedBoneRadius = 1.5f;	//選択中のボーンに描く球の半径
	constexpr int kSelectedBoneDivisions = 12;	//その球の分割数
	constexpr float kJointRadius = 1.0f;	//関節の球の半径
	constexpr float kBoneRadius = 0.3f;		//ボーンの太さ(カプセルの半径)
	constexpr float kPinRadius = 2.0f;	//ピンの位置に描く球の半径
	constexpr float kPoleRadius = 2.2f;	//ポールの目標の位置に描く球の半径

	//ワールド行列の平行移動成分(＝ボーンの位置)を取り出す
	VECTOR GetPosition(const DirectX::XMFLOAT4X4& m)
	{
		return VGet(m._41, m._42, m._43);
	}
}

void ViewportRenderer::Draw(const ViewportScene& scene) const
{
	DrawGridAndAxes();

	if (!scene.skeletonLoaded) return;
	if (scene.meshLoaded) DrawModel(scene);
	if (scene.showBones) DrawBones(scene);
}

void ViewportRenderer::DrawGridAndAxes(void) const
{
	const float half = kGridSize * 0.5f;
	const float step = kGridSize / kGridDivisions;
	const unsigned int gridColor = GetColor(70, 70, 70);

	for (int i = 0; i <= kGridDivisions; ++i)
	{
		const float pos = -half + i * step;
		DrawLine3D(VGet(pos, 0.0f, -half), VGet(pos, 0.0f, half), gridColor);
		DrawLine3D(VGet(-half, 0.0f, pos), VGet(half, 0.0f, pos), gridColor);
	}

	//原点のXYZ軸(X:赤 Y:緑 Z:青)
	const VECTOR origin = VGet(0.0f, 0.0f, 0.0f);
	DrawLine3D(origin, VGet(kAxisLength, 0.0f, 0.0f), GetColor(255, 0, 0));
	DrawLine3D(origin, VGet(0.0f, kAxisLength, 0.0f), GetColor(0, 255, 0));
	DrawLine3D(origin, VGet(0.0f, 0.0f, kAxisLength), GetColor(0, 0, 255));
}

void ViewportRenderer::DrawModel(const ViewportScene& scene) const
{
	//ライティングなし・裏面も描く(法線が怪しいモデルでも見えるように)
	SetUseLighting(FALSE);
	SetUseBackCulling(FALSE);
	scene.mesh.Draw();
	SetUseLighting(TRUE);
	SetUseBackCulling(TRUE);
}

void ViewportRenderer::DrawBones(const ViewportScene& scene) const
{
	//モデルに隠れないよう、Zバッファを使わずに手前に描く
	//ライトの影響で色が暗くならないよう、ライティングも切る
	SetUseZBuffer3D(FALSE);
	SetUseLighting(FALSE);

	BoneDrawStyle style;
	style.boneColor = GetColor(255, 255, 0);		//黄
	style.jointColor = GetColor(255, 100, 100);		//薄い赤
	style.selectedColor = GetColor(255, 0, 0);		//選択中(赤)
	style.hoveredColor = GetColor(255, 128, 0);		//カーソルが重なっている(オレンジ)
	style.jointRadius = kJointRadius;
	style.boneRadius = kBoneRadius;

	const int selected = scene.selectedBone;
	scene.skeleton.DrawDebugBones(scene.worldMatrices, style, selected, scene.hoveredBone);

	//選択中のボーンに大きい球を描く
	if (selected >= 0 && selected < static_cast<int>(scene.worldMatrices.size()))
	{
		DrawSphere3D(GetPosition(scene.worldMatrices[selected]), kSelectedBoneRadius, kSelectedBoneDivisions,
			style.selectedColor, style.selectedColor, TRUE);
	}

	//IKのピンとポール
	DrawIKMarkers(scene);

	SetUseLighting(TRUE);
	SetUseZBuffer3D(TRUE);
}

void ViewportRenderer::DrawIKMarkers(const ViewportScene& scene) const
{
	//ピンの位置に球を描く
	const unsigned int pinColor = GetColor(200, 80, 255);
	for (const IKPin& pin : scene.pins)
	{
		const VECTOR pos = VGet(pin.position.x, pin.position.y, pin.position.z);
		DrawSphere3D(pos, kPinRadius, kSelectedBoneDivisions, pinColor, pinColor, TRUE);
	}

	//IKモード中は、ひざ・ひじからポールの目標へ線を引き、目標に緑の球を描く
	if (scene.polePosition == nullptr) return;
	int rootBone = -1;
	int midBone = -1;
	if (TwoBoneIK::FindChain(scene.skeleton, scene.selectedBone, rootBone, midBone)
		&& midBone < static_cast<int>(scene.worldMatrices.size()))
	{
		const unsigned int poleColor = GetColor(80, 255, 120);
		const DirectX::XMFLOAT3& pole = *scene.polePosition;
		const VECTOR polePos = VGet(pole.x, pole.y, pole.z);
		DrawLine3D(GetPosition(scene.worldMatrices[midBone]), polePos, poleColor);
		DrawSphere3D(polePos, kPoleRadius, kSelectedBoneDivisions, poleColor, poleColor, TRUE);
	}
}
