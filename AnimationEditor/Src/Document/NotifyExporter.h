#pragma once
#include<string>
#include<vector>
#include"../Animation/AnimationClip.h"

/// <summary>
/// 通知(ノーティファイ)をJSONファイルに書き出す
/// 全クリップの通知を1つのファイルにまとめる。文字コードはUTF-8、時刻は秒
/// 通知は開始の時刻の順に並べる
/// </summary>
namespace NotifyExporter
{
	//全クリップの通知をJSONファイルに書き出す(失敗したらoutErrorに理由)
	bool Export(const std::string& filePath, const std::vector<AnimationClip>& clips, std::string& outError);

	//全クリップの通知をJSONの文字列にする
	std::string ToJson(const std::vector<AnimationClip>& clips);
}