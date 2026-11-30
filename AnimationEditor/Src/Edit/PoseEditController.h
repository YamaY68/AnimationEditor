#pragma once
#include<vector>
#include<DirectXMath.h>
#include"../Animation/Skeleton.h"
#include"../Animation/Pose.h"
#include"../Viewport/BoneGizmo.h"
#include"IKPinSet.h"
#include"EditorState.h"

/// <summary>
/// 姿勢の編集のルールをまとめて受け持つ
///
/// ・ギズモを描き、ドラッグされたボーンの姿勢を書き換える
/// ・姿勢を変えたボーンに、オートキーでキーを打つ
/// ・IKのピンを管理し、姿勢を変えたらピン留めした先端がその場に残るように解き直す
/// ・ドラッグ1回ごとのUndoの区切りや、編集したら再生を止めるといった後始末
/// </summary>
class PoseEditController
{
public:
	/// <summary>
	/// ギズモを描き、編集された姿勢にキーを打ち、ピンを解き直す(毎フレーム、インスペクターのあとに呼ぶ)
	/// </summary>
	/// <param name="skeleton">ボーンの親子関係</param>
	/// <param name="worldMatrices">各ボーンのワールド行列(今の姿勢)</param>
	/// <param name="inOutPose">表示している姿勢(ギズモ・IKで書き換わる)</param>
	/// <param name="state">オートキー・クリップ・再生の状態</param>
	/// <param name="gizmoBone">ギズモを出すボーン(-1なら出さない)</param>
	/// <param name="poseEditedByInspector">このフレームでインスペクターが姿勢を変えたか</param>
	/// <returns>キーを打ったか(姿勢を計算し直す必要があるか)</returns>
	bool Update(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
		Pose& inOutPose, EditorState& state, int gizmoBone, bool poseEditedByInspector);

	//今のクリップを伝える(クリップが替わっていたら、前のクリップの姿勢で置いたピンを外す)
	void SyncClip(int currentClipIndex);
	//先端のボーンをピン留め・解除する(IKのチェーンが作れるボーンだけ)
	void TogglePin(const Skeleton& skeleton, int boneIndex, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices);
	//すべてのピンを外す(モデルが替わったときなど)
	void ClearPins(void) { pins_.Clear(); }

	//ギズモ(ショートカットでの切り替えや、マウスがギズモの上にあるかの判定に使う)
	BoneGizmo& GetGizmo(void) { return gizmo_; }
	const BoneGizmo& GetGizmo(void)const { return gizmo_; }
	//ピン留めしたIKの一覧(描画に使う)
	const std::vector<IKPin>& GetPins(void)const { return pins_.GetPins(); }
	//画面に描くIKのポールの目標(IKモード中だけ。それ以外はnullptr)
	const DirectX::XMFLOAT3* GetDisplayPolePosition(void)const;

private:
	//ギズモを描く(ピンにポールが固定されていれば、その位置を使う)
	//戻り値:ギズモで姿勢を書き換えたボーン
	std::vector<int> DrawGizmo(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
		Pose& inOutPose, int gizmoBone);
	//姿勢を変えたボーンに、オートキーでキーを打つ(戻り値:キーを打ったか)
	bool KeyChangedBones(const std::vector<int>& bones, const Pose& pose, const Skeleton& skeleton, EditorState& state);
	//ピン留めした先端をIKで動かしたら、ピンもそこへ移す(ポールを動かしたら、ピンにポールを持たせる)
	void MovePinWithGizmo(int gizmoBone);
	//一緒に動いたボーン(IKの根元・中間、ピンで解き直したボーン)の編集の範囲を、選んでいるボーンにそろえる
	//選んでいるボーンの前後のキーの時刻に、その時刻の今の修正分をキーとして残す(キーを打つ前に呼ぶ)
	//(残さないと、キーが1つだけになり、修正がアニメーション全体にかかってしまうため)
	void LimitToEditRange(const std::vector<int>& bones, int editedBone, EditorState& state)const;
	//ドラッグが終わったらUndoの区切りを付け、姿勢を変えたら再生を止める
	void FinishEdit(EditorState& state, bool poseEdited);

	BoneGizmo gizmo_;			//選択中のボーンを動かすギズモ
	IKPinSet pins_;				//ピン留めしたIK
	int pinnedClipIndex_ = -1;	//ピンを置いたときのクリップ(クリップが替わったらピンを外す)
};
