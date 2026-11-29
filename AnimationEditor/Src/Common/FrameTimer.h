#pragma once
#include<DxLib.h>

/// <summary>
/// 前のフレームからの経過時間を測る
/// (決め打ちの1/60秒だと、DebugとReleaseなど処理の速さが違うと再生速度が変わってしまうため、実際の時間を測る)
/// </summary>
class FrameTimer
{
public:
	/// <summary>
	/// 前のフレームからの経過時間を測る(毎フレームの最初に1回だけ呼ぶ)
	/// 止まっていたあと(ブレークポイントやウィンドウのドラッグ)に時間が大きく飛ばないよう、上限で切る
	/// </summary>
	/// <returns>経過時間(秒)。最初の1回は0</returns>
	float Tick(void);

private:
	LONGLONG lastTime_ = 0;	//前のフレームの時刻(マイクロ秒。GetNowHiPerformanceCountの値。0:まだ無い)
};
