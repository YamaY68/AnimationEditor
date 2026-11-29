#pragma once
#include<vector>
#include<DirectXMath.h>
#include"../Animation/Skeleton.h"
#include"../Animation/Pose.h"
#include<imgui.h>
#include<ImGuizmo.h>

/// <summary>
/// 選択中のボーンを動かすギズモ(ImGuizmoを使用)
/// </summary>
class BoneGizmo
{
public:
	//操作の種類
	enum class Operation { Translate, Rotate, IK };
	//軸の向き(Local:ボーン自身の向き World:ワールドの向き)
	enum class Space { Local, World };
	//IKモードの中で何を動かすか(Move:目標の位置 Rotate:目標の向き Pole:ひざ・ひじの向き)
	enum class IKMode { Move, Rotate, Pole };

	/// <summary>
	/// 選択中のボーンにギズモを描き、ドラッグされたら姿勢を書き換える
	/// </summary>
	/// <param name="skeleton">ボーンの親子関係</param>
	/// <param name="worldMatrices">各ボーンのワールド行列</param>
	/// <param name="inOutPose">今表示している姿勢(ドラッグするとここが書き換わる)</param>
	/// <param name="boneIndex">選択中のボーン(-1ならギズモを出さない)</param>
	/// <param name="pinnedPole">ピンに固定されたポールの位置(無ければnullptr。今の曲がる向きから求める)</param>
	/// <returns>姿勢を書き換えたボーン(書き換えていなければ空)</returns>
	std::vector<int> Draw(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
		Pose& inOutPose, int boneIndex, const DirectX::XMFLOAT3* pinnedPole = nullptr);

	//操作を切り替える(IKに入るときは、IK移動から始める)
	void SetOperation(Operation op);
	//右クリック用の切り替え
	//通常:移動 ⇔ 回転  IKモード中:IK移動 → IK回転 → ポール → IK移動
	void ToggleOperation(void);
	void ToggleSpace(void) { space_ = (space_ == Space::Local) ? Space::World : Space::Local; }
	Operation GetOperation(void)const { return operation_; }
	//IKの目標の位置と向き(ワールド)
	const DirectX::XMFLOAT3& GetIKTargetPosition(void)const { return ikTargetPosition_; }
	const DirectX::XMFLOAT4& GetIKTargetRotation(void)const { return ikTargetRotation_; }
	IKMode GetIKMode(void)const { return ikMode_; }
	//ポールの目標の位置(ワールド)
	const DirectX::XMFLOAT3& GetIKPolePosition(void)const { return ikPolePosition_; }
	//このフレームでIKのギズモを出したか(ポールの目印を描くかどうか)
	bool IsIKActive(void)const { return drawn_ && operation_ == Operation::IK; }
	//マウスがギズモの上にあるか
	bool IsHovered(void)const;
	//ギズモをドラッグ中か
	bool IsUsing(void)const;

private:
	//今のモードを画面の左上に表示する
	void DrawStatus(void)const;

	//---------- Drawの部品 ----------
	//ギズモを出せるか(ボーンの番号が範囲内か。IKならチェーンが作れるか。作れなければ理由を表示する)
	bool CanDraw(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
		const Pose& pose, int boneIndex)const;
	//ImGuizmoの描く場所と、使えるかどうか(UIの上では使わない)を設定する
	static void SetupImGuizmo(void);
	//IKの目標の位置・向き・ポールを、今の姿勢に合わせる(ドラッグ中は動かした値のまま)
	void SyncIKTargets(const Skeleton& skeleton, const std::vector<DirectX::XMFLOAT4X4>& worldMatrices,
		int boneIndex, const DirectX::XMFLOAT3* pinnedPole);
	//IKのギズモを出す位置と向き(ポールなら位置だけ)
	DirectX::XMFLOAT4X4 MakeIKGizmoMatrix(void)const;
	//今のモードを、ImGuizmoの操作の種類(移動・回転)にする
	ImGuizmo::OPERATION GetImGuizmoOperation(void)const;
	//今のモードを、ImGuizmoの軸の向き(ローカル・ワールド)にする
	ImGuizmo::MODE GetImGuizmoMode(void)const;

	//---------- ドラッグされたときの姿勢の書き換え(戻り値:書き換えたボーン) ----------
	//移動:平行移動だけを書き換える
	std::vector<int> ApplyTranslate(const DirectX::XMFLOAT4X4& gizmoMatrix, const Skeleton& skeleton,
		const std::vector<DirectX::XMFLOAT4X4>& worldMatrices, Pose& inOutPose, int boneIndex)const;
	//回転:回転だけを書き換える
	std::vector<int> ApplyRotate(const DirectX::XMFLOAT4X4& gizmoMatrix, const Skeleton& skeleton,
		const std::vector<DirectX::XMFLOAT4X4>& worldMatrices, Pose& inOutPose, int boneIndex)const;
	//IK:目標(またはポール)を更新して、根元・中間・先端の回転を解き直す
	std::vector<int> ApplyIK(const DirectX::XMFLOAT4X4& gizmoMatrix, const Skeleton& skeleton,
		const std::vector<DirectX::XMFLOAT4X4>& worldMatrices, Pose& inOutPose, int boneIndex);

	bool drawn_ = false;	//このフレームでギズモを描いたか
	Operation operation_ = Operation::Translate;	//操作の種類(移動・回転・IK)
	Space space_ = Space::Local;					//軸の向き(ローカル・ワールド)

	//---------- IK ----------
	IKMode ikMode_ = IKMode::Move;	//IKモードで何を動かすか
	DirectX::XMFLOAT3 ikTargetPosition_ = { 0.0f, 0.0f, 0.0f };			//目標の位置(ワールド)
	DirectX::XMFLOAT4 ikTargetRotation_ = { 0.0f, 0.0f, 0.0f, 1.0f };	//先端の目標の向き(ワールド)
	DirectX::XMFLOAT3 ikPolePosition_ = { 0.0f, 0.0f, 0.0f };			//ポールの目標の位置(ワールド)
};