#pragma once
#include<vector>
#include<DirectXMath.h>
#include"Skeleton.h"
#include"Pose.h"
#include"../Edit/EditorState.h"

/// <summary>
/// 再生の状態(クリップ・時刻・ブレンド)から、表示する姿勢を求める
///
/// 姿勢は条件(クリップ・時刻・ブレンドの設定)が変わったときだけ計算し直す
/// (毎フレーム計算し直すと、オートキーOFFでいじった姿勢が元に戻ってしまうため)
/// </summary>
class PosePlayer
{
public:
	//モデルが替わったときに呼ぶ(バインドポーズにして、次のUpdateで必ず計算し直す)
	void Reset(const Skeleton& skeleton);
	//次のUpdateで必ず計算し直す(クリップの中身を読み込んだ・Undoしたときなど)
	void MarkDirty(void) { dirty_ = true; }

	/// <summary>
	/// 必要なら姿勢を計算し直し、各ボーンのワールド行列を求める
	/// </summary>
	/// <param name="skeleton">ボーンの親子関係</param>
	/// <param name="state">クリップ・再生時刻・ブレンドの設定</param>
	/// <param name="forceResample">条件に関係なく計算し直すか(キーを変更したときなど)</param>
	void Update(const Skeleton& skeleton, const EditorState& state, bool forceResample);

	//表示している姿勢(インスペクターやギズモで編集するので、書き換えられる形でも返す)
	Pose& GetPose(void) { return finalPose_; }
	const Pose& GetPose(void)const { return finalPose_; }
	//各ボーンのワールド行列(Updateで求めたもの)
	const std::vector<DirectX::XMFLOAT4X4>& GetWorldMatrices(void)const { return worldMatrices_; }

private:
	//今のクリップ(とブレンド先)から姿勢を求める
	void Sample(const Skeleton& skeleton, const EditorState& state, const AnimationClip& clip);

	//前回姿勢を求めたときの条件。これが変わったら計算し直す
	struct SampleInputs
	{
		int clipIndex = -1;
		float time = -1.0f;
		bool blendEnabled = false;
		int blendTargetIndex = -1;
		float blendWeight = -1.0f;
		bool operator==(const SampleInputs&)const = default;
	};

	Pose currentPose_;		//今のクリップの姿勢
	Pose targetPose_;		//ブレンド先の姿勢
	Pose finalPose_;		//表示する姿勢(ブレンド後。インスペクターやギズモで編集するのもこれ)
	std::vector<DirectX::XMFLOAT4X4> worldMatrices_;	//各ボーンのワールド行列

	SampleInputs lastInputs_;	//前回姿勢を求めたときの条件
	bool dirty_ = true;			//条件に関係なく、次のUpdateで計算し直すか
};
