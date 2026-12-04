#include "QuitConfirmDialog.h"
#include<imgui.h>

//日本語の文字列をUTF-8で書くためのマクロ(ImGuiはUTF-8の文字列しか表示できないため)
#define U8(text) reinterpret_cast<const char*>(u8##text)

namespace
{
	constexpr const char* kPopupId = "Quit";	//ポップアップのID(タイトルにも出る)
	constexpr float kButtonWidth = 120.0f;		//ボタンの幅
}

bool QuitConfirmDialog::Draw(ImFont* japaneseFont)
{
	//開くのを頼まれていたら開く
	//(開いたフレームは、開くきっかけになったESCがまだ押された扱いなので、キーを見ない)
	bool justOpened = false;
	if (requestOpen_)
	{
		requestOpen_ = false;
		if (!ImGui::IsPopupOpen(kPopupId))
		{
			ImGui::OpenPopup(kPopupId);
			justOpened = true;
		}
	}

	//画面の真ん中に出す
	const ImGuiIO& io = ImGui::GetIO();
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

	//モーダル(開いている間は、ほかのウィンドウを操作できない)
	if (!ImGui::BeginPopupModal(kPopupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
	{
		return false;
	}

	//メッセージ(日本語のフォントが無ければ英語)
	if (japaneseFont != nullptr)
	{
		ImGui::PushFont(japaneseFont);
		ImGui::Text(U8("終了しますか？"));
		ImGui::TextDisabled(U8("書き出していない編集は失われます"));
		ImGui::PopFont();
	}
	else
	{
		ImGui::Text("Quit AnimationEditor?");
		ImGui::TextDisabled("Edits that are not exported will be lost.");
	}
	ImGui::Spacing();

	//終了する(Enter) / 閉じる(Esc)
	const bool canUseKeys = !justOpened;
	bool quit = false;
	if (ImGui::Button("Quit (Enter)", ImVec2(kButtonWidth, 0.0f))
		|| (canUseKeys && ImGui::IsKeyPressed(ImGuiKey_Enter, false)))
	{
		quit = true;
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel (Esc)", ImVec2(kButtonWidth, 0.0f))
		|| (canUseKeys && ImGui::IsKeyPressed(ImGuiKey_Escape, false)))
	{
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
	return quit;
}
