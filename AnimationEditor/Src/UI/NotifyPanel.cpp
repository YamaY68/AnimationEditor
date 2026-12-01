#include "NotifyPanel.h"
#include<imgui.h>
#include<algorithm>
#include<cstring>
#include<utility>
#include"../Common/EditorConstants.h"

namespace
{
	constexpr ImVec2 kWindowSize(460.0f, 260.0f);
	constexpr float kNameColumnWidth = 140.0f;	//名前の列の幅
	constexpr float kTimeColumnWidth = 60.0f;	//時刻の列の幅
	constexpr float kNewRangeLength = 0.2f;		//「Add Range」で追加する区間の長さ(秒)
	constexpr ImU32 kActiveRowColor = IM_COL32(200, 120, 40, 110);	//今の時刻に起きている通知の行の色
	constexpr float kArgColumnWidth = 100.0f;	//引数の列の幅
	//名前の入力欄(std::stringは直接編集できないので、一度char配列に写して編集する)
	//戻り値:名前を変更したか
	template<int N>
	bool InputName(const char* label, char(&buffer)[N], std::string& inOutName)
	{
		const size_t length = (std::min)(inOutName.size(), static_cast<size_t>(N - 1));
		std::memcpy(buffer, inOutName.data(), length);
		buffer[length] = '\0';
		if (!ImGui::InputText(label, buffer, N)) return false;
		inOutName = buffer;
		return true;
	}
}

void NotifyPanel::Draw(EditorState& state, ImFont* japaneseFont)
{
	ImGui::SetNextWindowSize(kWindowSize, ImGuiCond_FirstUseEver);
	if (ImGui::Begin("Notifies"))
	{
		AnimationClip* clip = state.GetActiveClip();
		if (clip == nullptr)
		{
			ImGui::TextDisabled("No clip");
		}
		else
		{
			DrawToolbar(*clip, state, japaneseFont);
			ImGui::Separator();
			DrawNotifyTable(*clip, state, japaneseFont);
		}
	}
	ImGui::End();
}

void NotifyPanel::DrawToolbar(AnimationClip& clip, EditorState& state, ImFont* japaneseFont)
{
	const float now = std::clamp(state.playback.time, 0.0f, clip.duration_);

	//次に追加する通知の名前
	if (japaneseFont != nullptr) ImGui::PushFont(japaneseFont);
	ImGui::SetNextItemWidth(kNameColumnWidth);
	ImGui::InputText("##NewName", newName_, kNameBufferSize);
	if (japaneseFont != nullptr) ImGui::PopFont();

	//今の時刻に一瞬の通知を追加する
	ImGui::SameLine();
	if (ImGui::Button("Add"))
	{
		state.RecordUndo();
		clip.notifies_.push_back({ newName_, now, now });
	}
	//今の時刻から区間の通知を追加する(終了は後から調整する)
	ImGui::SameLine();
	if (ImGui::Button("Add Range"))
	{
		state.RecordUndo();
		clip.notifies_.push_back({ newName_, now, (std::min)(now + kNewRangeLength, clip.duration_) });
	}
	//開始の時刻の順に並べ替える
	ImGui::SameLine();
	if (ImGui::Button("Sort"))
	{
		state.RecordUndo();
		std::stable_sort(clip.notifies_.begin(), clip.notifies_.end(),
			[](const AnimNotify& a, const AnimNotify& b) { return a.startTime < b.startTime; });
	}
	ImGui::SameLine();
	ImGui::Checkbox("Percent", &showRate_);
	ImGui::SameLine();
	ImGui::TextDisabled(showRate_ ? "Now %.2f%%" : "Now %.3fs", ToDisplay(now, clip.duration_));
}

void NotifyPanel::DrawNotifyTable(AnimationClip& clip, EditorState& state, ImFont* japaneseFont)
{
	if (clip.notifies_.empty())
	{
		ImGui::TextDisabled("No notifies. Type a name and press Add.");
		return;
	}

	constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV
		| ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
	if (!ImGui::BeginTable("NotifyTable", 5 ,kFlags)) return;

	ImGui::TableSetupScrollFreeze(0, 1);
	ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, kNameColumnWidth);
	ImGui::TableSetupColumn("Arg", ImGuiTableColumnFlags_WidthFixed, kArgColumnWidth);   // ← 追加
	ImGui::TableSetupColumn("Start", ImGuiTableColumnFlags_WidthFixed, kTimeColumnWidth);
	ImGui::TableSetupColumn("End", ImGuiTableColumnFlags_WidthFixed, kTimeColumnWidth);
	ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
	ImGui::TableHeadersRow();
	//削除は表を描き終えてから行う(描いている途中に配列を縮めないため)
	int removeIndex = -1;
	for (int i = 0; i < static_cast<int>(clip.notifies_.size()); ++i)
	{
		if (DrawNotifyRow(i, clip, state, japaneseFont)) removeIndex = i;
	}
	ImGui::EndTable();

	if (removeIndex >= 0)
	{
		state.RecordUndo();
		clip.notifies_.erase(clip.notifies_.begin() + removeIndex);
	}
}

bool NotifyPanel::DrawNotifyRow(int index, AnimationClip& clip, EditorState& state, ImFont* japaneseFont)
{
	AnimNotify& notify = clip.notifies_[index];
	const float now = std::clamp(state.playback.time, 0.0f, clip.duration_);
	bool remove = false;

	ImGui::PushID(index);	//行ごとにIDを分ける(無いと全行の入力欄が連動する)
	ImGui::TableNextRow();

	//今の時刻に起きている通知は、行の色を変えて分かるようにする
	if (notify.IsActiveAt(now, EditorConst::kFrameDuration * 0.5f))
	{
		ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, kActiveRowColor);
	}

	//名前
	ImGui::TableNextColumn();
	char nameBuffer[kNameBufferSize];
	if (japaneseFont != nullptr) ImGui::PushFont(japaneseFont);
	ImGui::SetNextItemWidth(-FLT_MIN);
	InputName("##Name", nameBuffer, notify.name);
	if (japaneseFont != nullptr) ImGui::PopFont();
	TrackUndo(clip, state);

	//引数(名前と同じく、char配列に写して編集する)
	ImGui::TableNextColumn();
	char argBuffer[kNameBufferSize];
	ImGui::SetNextItemWidth(-FLT_MIN);
	InputName("##Arg", argBuffer, notify.arg);
	TrackUndo(clip, state);

	//開始・終了の時刻
	ImGui::TableNextColumn();
	ImGui::SetNextItemWidth(-FLT_MIN);
	InputTime("##Start", notify.startTime, clip.duration_);
	TrackUndo(clip, state);

	ImGui::TableNextColumn();
	ImGui::SetNextItemWidth(-FLT_MIN);
	InputTime("##End", notify.endTime, clip.duration_);
	TrackUndo(clip, state);

	//ボタン:今の時刻を開始/終了にする・その時刻へ移動する・削除する
	ImGui::TableNextColumn();
	if (ImGui::SmallButton("S"))
	{
		state.RecordUndo();
		const float length = notify.endTime - notify.startTime;	//区間の長さは保ったまま動かす
		notify.startTime = now;
		notify.endTime = now + (std::max)(length, 0.0f);
	}
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Move start to current time");
	ImGui::SameLine();
	if (ImGui::SmallButton("E"))
	{
		state.RecordUndo();
		notify.endTime = now;
	}
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Set end to current time (range notify)");
	ImGui::SameLine();
	if (ImGui::SmallButton("Go"))
	{
		state.playback.time = notify.startTime;
		state.playback.isPlaying = false;
	}
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Jump to start time");
	ImGui::SameLine();
	if (ImGui::SmallButton("X")) remove = true;
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Delete");
	ImGui::SameLine();
	ImGui::TextDisabled(notify.IsRange() ? "range" : "instant");

	ClampTimes(notify, clip.duration_);
	ImGui::PopID();
	return remove;
}

void NotifyPanel::TrackUndo(AnimationClip& clip, EditorState& state)
{
	//入力を始めたら、編集前の一覧を覚えておく
	if (ImGui::IsItemActivated())
	{
		beforeEdit_ = clip.notifies_;
	}
	//値を変えて入力を終えたら、編集前の一覧をUndoの履歴に積む
	//(履歴は「今のクリップの状態」を積むので、一時的に編集前に戻して積み、すぐに編集後へ戻す)
	if (ImGui::IsItemDeactivatedAfterEdit())
	{
		std::swap(clip.notifies_, beforeEdit_);
		state.RecordUndo();
		std::swap(clip.notifies_, beforeEdit_);
	}
}

void NotifyPanel::ClampTimes(AnimNotify& notify, float duration)
{
	//入力中は数値をそのまま残し、入力していないときだけ範囲に収める(入力の途中で値が変わらないように)
	if (ImGui::IsAnyItemActive()) return;
	notify.startTime = std::clamp(notify.startTime, 0.0f, duration);
	notify.endTime = std::clamp(notify.endTime, notify.startTime, duration);
}

bool NotifyPanel::InputTime(const char* label, float& inOutTime, float duration) const
{
	//秒のときは、そのまま編集する
	if (!showRate_ || duration <= 0.0f)
	{
		return ImGui::InputFloat(label, &inOutTime, 0.0f, 0.0f, "%.3f");
	}

	//%のときは、%に直して編集し、秒に戻す
	float percent = inOutTime / duration * 100.0f;
	if (!ImGui::InputFloat(label, &percent, 0.0f, 0.0f, "%.2f")) return false;
	inOutTime = percent / 100.0f * duration;
	return true;
}

float NotifyPanel::ToDisplay(float time, float duration) const
{
	if (!showRate_ || duration <= 0.0f) return time;
	return time / duration * 100.0f;
}