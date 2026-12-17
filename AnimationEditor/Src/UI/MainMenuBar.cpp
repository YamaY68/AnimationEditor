#include "MainMenuBar.h"
#include<imgui.h>
#include"FileDialogHelper.h"

MenuResult MainMenuBar::Draw(HWND hWnd)
{
	MenuResult result;

	if (ImGui::BeginMainMenuBar())
	{
		if (ImGui::BeginMenu("File"))
		{
			//読み込み中のモデルに、アニメーションFBXを追加する
			if (ImGui::MenuItem("AddAnimation(.fbx)"))
			{
				std::string path = OpenFbxFileDialog(hWnd);
				if (!path.empty())
				{
					result.action = MenuAction::AddAnimation;
					result.filePath = path;
				}
			}

			ImGui::Separator();

			//編集したアニメーションを、ボーンとアニメーションだけのFBXに書き出す
			if (ImGui::MenuItem("Export FBX (Current Clip)"))
			{
				std::string path = SaveFbxFileDialog(hWnd);
				if (!path.empty())
				{
					result.action = MenuAction::ExportCurrentClip;
					result.filePath = path;
				}
			}
			if (ImGui::MenuItem("Export FBX (All Clips)"))
			{
				std::string path = SaveFbxFileDialog(hWnd);
				if (!path.empty())
				{
					result.action = MenuAction::ExportAllClips;
					result.filePath = path;
				}
			}

			ImGui::Separator();

			//JSONファイルから通知を読み込む(同じ名前のクリップの通知を置き換える)
			if (ImGui::MenuItem("Import Notifies (.json)"))
			{
				std::string path = OpenJsonFileDialog(hWnd);
				if (!path.empty())
				{
					result.action = MenuAction::ImportNotifies;
					result.filePath = path;
				}
			}
			if (ImGui::MenuItem("Export Notifies (Current Clip)"))
			{
				std::string path = SaveJsonFileDialog(hWnd);
				if (!path.empty())
				{
					result.action = MenuAction::ExportNotifiesCurrent;
					result.filePath = path;
				}
			}
			if (ImGui::MenuItem("Export Notifies (All Clips)"))
			{
				std::string path = SaveJsonFileDialog(hWnd);
				if (!path.empty())
				{
					result.action = MenuAction::ExportNotifiesAll;
					result.filePath = path;
				}
			}
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}
	return result;
}