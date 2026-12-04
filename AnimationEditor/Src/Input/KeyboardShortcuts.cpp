#include "KeyboardShortcuts.h"
#include<imgui.h>

namespace
{
	//1回押したら1回だけ反応する(押しっぱなしで繰り返さない)
	bool IsPressedOnce(ImGuiKey key)
	{
		return ImGui::IsKeyPressed(key, false);
	}
}

ShortcutCommands KeyboardShortcuts::Read(bool gizmoDragging)
{
	ShortcutCommands commands;

	//文字入力中は、キーを文字として使うのでショートカットにしない
	const ImGuiIO& io = ImGui::GetIO();
	if (io.WantTextInput) return commands;
	//ダイアログ(終了の確認など)を開いている間は、キーはダイアログが使う
	if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) return commands;

	if (!io.KeyCtrl)
	{
		//---------- Ctrlを押していないときのキー ----------
		commands.toggleHelp = IsPressedOnce(ImGuiKey_Tab);
		commands.toggleBones = IsPressedOnce(ImGuiKey_B);
		commands.togglePin = IsPressedOnce(ImGuiKey_P);
		commands.requestQuit = IsPressedOnce(ImGuiKey_Escape);

		//ギズモの切り替え(ドラッグ中は切り替えない)
		if (!gizmoDragging)
		{
			if (IsPressedOnce(ImGuiKey_W)) commands.gizmoOperation = BoneGizmo::Operation::Translate;
			if (IsPressedOnce(ImGuiKey_E)) commands.gizmoOperation = BoneGizmo::Operation::Rotate;
			if (IsPressedOnce(ImGuiKey_I)) commands.gizmoOperation = BoneGizmo::Operation::IK;
			commands.toggleGizmoSpace = IsPressedOnce(ImGuiKey_X);
		}
		return commands;
	}

	//---------- Ctrlを押しているときのキー ----------
	//(押しっぱなしで、続けて元に戻す・やり直すができるように、繰り返しも受け付ける)
	commands.undo = ImGui::IsKeyPressed(ImGuiKey_Z) && !io.KeyShift;
	commands.redo = ImGui::IsKeyPressed(ImGuiKey_Y) || (ImGui::IsKeyPressed(ImGuiKey_Z) && io.KeyShift);
	return commands;
}
