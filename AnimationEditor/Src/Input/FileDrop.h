#pragma once
#include<string>
#include<vector>

/// <summary>
/// ウィンドウにドラッグ＆ドロップされたファイルの受け取り
/// (受け取ったファイルで何をするかは、呼び出す側が決める)
/// </summary>
namespace FileDrop
{
	/// <summary>
	/// ドロップされたファイルを全部取り出す(取り出したものはDxLib側のリストから消える)
	/// </summary>
	/// <returns>ドロップされたファイルのパス(Shift-JIS)。無ければ空</returns>
	std::vector<std::string> TakeDroppedFiles(void);

	//FBXファイルか(拡張子が .fbx か。大文字・小文字は区別しない)
	bool IsFbxFile(const std::string& path);
}
