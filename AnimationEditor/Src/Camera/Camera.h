#pragma once
#include<DxLib.h>
#include<DirectXMath.h>

/// <summary>
/// 注視点のまわりを回るカメラ
/// 右ドラッグ:注視点のまわりを回転  中ドラッグ:平行移動  ホイール:近づく・離れる
/// </summary>
class Camera
{
public:
	Camera(void);
	~Camera(void) = default;

	/// <summary>
	/// マウスの操作でカメラを動かす
	/// </summary>
	/// <param name="UsingUI">UIを操作中か(trueならカメラを動かさない)</param>
	void Update(bool UsingUI = false);

	//今のカメラの位置・向き・描画範囲をDxLibに設定する
	void ApplyToDxLib(void)const;

	//注視点(カメラが見ている点)
	void SetTarget(const VECTOR& target) { target_ = target; }
	VECTOR GetTarget(void)const { return target_; }

	//注視点からカメラまでの距離
	void SetDistance(float distance) { distance_ = distance; }
	float GetDistance(void)const { return distance_; }

	/// <summary>
	/// 指定した球がちょうど画面に収まるように、注視点・距離・描画範囲を合わせる
	/// (モデルの大きさはモデルごとにバラバラなので、読み込んだときに合わせる)
	/// </summary>
	/// <param name="center">球の中心</param>
	/// <param name="radius">球の半径</param>
	void Frame(const VECTOR& center, float radius);

	/// <summary>
	/// 指定した箱がちょうど画面に収まるように合わせる(箱がすっぽり入る球で Frame する)
	/// </summary>
	/// <param name="minPos">箱の最小の点(各軸の一番小さい値)</param>
	/// <param name="maxPos">箱の最大の点(各軸の一番大きい値)</param>
	void FrameBox(const DirectX::XMFLOAT3& minPos, const DirectX::XMFLOAT3& maxPos);

private:
	VECTOR target_;		//注視点
	float distance_;	//注視点からカメラまでの距離
	float yaw_;			//注視点のまわりの横の角度(ラジアン)
	float pitch_;		//注視点のまわりの縦の角度(ラジアン)
	float minDistance_;	//注視点に近づける限界
	float maxDistance_;	//注視点から離れられる限界
	float nearClip_;	//これより手前は描かない
	float farClip_;		//これより奥は描かない
	int prevMouseX_;	//前のフレームのマウスの位置(ドラッグした量を求めるため)
	int prevMouseY_;
};
