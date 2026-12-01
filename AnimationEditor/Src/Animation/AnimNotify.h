#pragma once
#include<string>

struct AnimNotify
{
	std::string name;	//通知の名前
	float startTime = 0.0f;
	float endTime = 0.0f;
	std::string arg;
	//区間の通知か
	bool IsRange(void)const { return endTime > startTime; }
	/// <summary>
	/// 指定時刻にこの通知が起きているか
	/// </summary>
	/// <param name="time"></param>
	/// <param name="tolerance"></param>
	/// <returns></returns>
	bool IsActiveAt(float time, float tolerance)const {
		if (IsRange())return time >= startTime && time <= endTime;
		return time >= startTime - tolerance && time <= startTime + tolerance;
	}
};
