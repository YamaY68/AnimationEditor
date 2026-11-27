#pragma once
#include<vector>
#include<DirectXMath.h>
#include"../Animation/Skeleton.h"
#include"../Fbx/FbxMeshModel.h"
#include"../Edit/IKPinSet.h"

/// <summary>
/// 3Dビューに描くもの(描画するだけで書き換えないので、すべて読み取り専用)
/// </summary>
struct ViewportScene
{
	const Skeleton& skeleton;									//ボーンの親子関係
	const FbxMeshModel& mesh;									//モデルのメッシュ
	const std::vector<DirectX::XMFLOAT4X4>& worldMatrices;		//各ボーンのワールド行列(今の姿勢)
	const std::vector<IKPin>& pins;								//ピン留めしたIK
	bool skeletonLoaded;		//モデル(ボーン)を読み込んでいるか
	bool meshLoaded;			//メッシュを読み込んでいるか
	bool showBones;				//ボーンを表示するか
	int selectedBone;			//選択中のボーン(-1:なし)
	int hoveredBone;			//カーソルが重なっているボーン(-1:なし)
	const DirectX::XMFLOAT3* polePosition;	//IKのポールの目標(IKモード中だけ。それ以外はnullptr)
};

/// <summary>
/// 3Dビューの描画(グリッド・モデル・ボーン・IKの目印)
/// </summary>
class ViewportRenderer
{
public:
	//3Dビューを描く
	void Draw(const ViewportScene& scene)const;

private:
	//床のグリッドと原点のXYZ軸
	void DrawGridAndAxes(void)const;
	//モデルのメッシュ
	void DrawModel(const ViewportScene& scene)const;
	//ボーン(関節と線)・選択中のボーン・IKのピンとポール
	void DrawBones(const ViewportScene& scene)const;
	//IKのピンとポールの目印
	void DrawIKMarkers(const ViewportScene& scene)const;
};
