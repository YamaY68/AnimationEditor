#pragma once
#include<string>
#include<vector>
#include"../Animation/AnimNotify.h"

struct EditorState;

/// <summary>
/// 通知(ノーティファイ)をJSONファイルから読み込む
/// NotifyExporter で書き出した形式を読む:
///   { "clips": [ { "name": "Walk", "duration": 1.0,
///       "notifies": [ { "name": "Foot", "arg": "L", "type": "instant", "time": 0.25, "timeRate": 0.25 }, ... ] } ] }
/// 知らないキーは読み飛ばすので、項目が増えても読める
/// </summary>
namespace NotifyImporter
{
	/// <summary>
	/// JSONから読んだクリップ1つ分
	/// </summary>
	struct ClipNotifies
	{
		std::string name;					//クリップ名
		float duration = 0.0f;				//書き出したときのクリップの長さ(0なら不明)
		std::vector<AnimNotify> notifies;	//時刻は秒
		std::vector<float> startRates;		//割合(0～1)。無ければ-1(長さが違うクリップに合わせるときに使う)
		std::vector<float> endRates;
	};

	/// <summary>
	/// JSONの文字列を読む(失敗したらoutErrorに理由)
	/// </summary>
	bool Parse(const std::string& json, std::vector<ClipNotifies>& outClips, std::string& outError);

	/// <summary>
	/// JSONファイルを読み込み、クリップ名が同じクリップの通知を置き換える
	/// ファイルにクリップが1つだけで、同じ名前のクリップが無いときは、今のクリップに入れる
	/// 置き換える前の状態はUndoの履歴に積む
	/// </summary>
	/// <param name="outAppliedClips">通知を置き換えたクリップの数</param>
	/// <param name="outSkippedNames">同じ名前のクリップが無く、読み込めなかったクリップ名</param>
	bool Import(const std::string& filePath, EditorState& state,
		int& outAppliedClips, std::vector<std::string>& outSkippedNames, std::string& outError);
}
