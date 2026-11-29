#include "FrameTimer.h"
#include<algorithm>

namespace
{
	//1フレームの経過時間の上限(秒)
	//(ブレークポイントで止めたときや、ウィンドウをドラッグしている間に時間が大きく飛ばないように)
	constexpr float kMaxDeltaTime = 0.1f;
	constexpr float kMicroSecondsToSeconds = 1.0e-6f;	//マイクロ秒 → 秒
}

float FrameTimer::Tick(void)
{
	const LONGLONG now = GetNowHiPerformanceCount();
	const float elapsed = (lastTime_ > 0) ? static_cast<float>(now - lastTime_) * kMicroSecondsToSeconds : 0.0f;
	lastTime_ = now;

	//(std::min)と括弧で囲むのは、Windowsのminマクロと区別するため
	return (std::min)(elapsed, kMaxDeltaTime);
}
