#pragma once
#include<optional>
#include"../Viewport/BoneGizmo.h"

/// <summary>
/// このフレームで押されたショートカットキーを、命令の一覧にしたもの
/// (キーの割り当てと、押したときの処理を分けるため。処理は受け取った側が行う)
/// </summary>
struct ShortcutCommands
{
	bool toggleHelp = false;		//Tab:操作説明の表示を切り替える
	bool toggleBones = false;		//B:ボーンの表示を切り替える
	std::optional<BoneGizmo::Operation> gizmoOperation;	//W/E/I:ギズモを移動・回転・IKにする(押されていなければ空)
	bool toggleGizmoSpace = false;	//X:ギズモの軸をローカル・ワールドで切り替える
	bool togglePin = false;			//P:選択中の先端ボーンをピン留め・解除する
	bool undo = false;				//Ctrl+Z:元に戻す
	bool redo = false;				//Ctrl+Y / Ctrl+Shift+Z:やり直す
	bool requestQuit = false;		//Esc:終了の確認を出す
};

/// <summary>
/// キーボードのショートカット(どのキーで何をするかの割り当て)
/// </summary>
namespace KeyboardShortcuts
{
	/// <summary>
	/// このフレームで押されたショートカットを調べる(ImGuiのフレームの中で呼ぶ)
	/// 文字を入力している間と、ダイアログ(ポップアップ)を開いている間は、何も押されていない扱いにする
	/// </summary>
	/// <param name="gizmoDragging">ギズモをドラッグ中か(ドラッグ中はギズモの切り替えを受け付けない)</param>
	ShortcutCommands Read(bool gizmoDragging);
}
