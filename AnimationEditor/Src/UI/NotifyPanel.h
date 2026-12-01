#pragma once
#include<vector>
#include"../Animation/AnimNotify.h"
#include"../Edit/EditorState.h"

struct  ImFont;

class NotifyPanel
{
public:
	NotifyPanel(void) = default;
  ~NotifyPanel(void) = default;

  //通知ウィンドウを描画し、今のクリップの通知を編集する
  void Draw(EditorState& state, ImFont* japaneseFont);

private:
	//新しい通知の名前の入力欄と追加、並び替えのボタン
	void DrawToolbar(AnimationClip& clip, EditorState& state, ImFont* japaneaseFont);
	//通知の一覧
	void DrawNotifyTable(AnimationClip& clip, EditorState& state, ImFont* japaneaseFont);
	//通知１行分　削除されたらtrue
	bool DrawNotifyRow(int index, AnimationClip& clip, EditorState& state, ImFont* japaneaseFont);
	//直前の入力欄を編集したら、編集前の状態をUndoの履歴に積む
	void TrackUndo(AnimationClip& clip, EditorState& state);
	//時刻を０～クリップの長さに収め、終了が開始より前にならないようにする
	static void ClampTimes(AnimNotify& notify, float duration);
	static constexpr int kNameBufferSize = 64;	//名前の最大の長さ
	char newName_[kNameBufferSize] = "None";	//次に追加する通知の名前
	std::vector<AnimNotify>beforeEdit_;	//入力を始めたときの通知の一覧
	//時刻の入力欄(showRate_なら%で表示・入力する)。値を変えたらtrue
	bool InputTime(const char* label, float& inOutTime, float duration)const;
	//時刻を表示用の文字列にする(秒か%か)
	float ToDisplay(float time, float duration)const;
	bool showRate_ = false;	//時刻をクリップの長さに対する割合(%)で表示するか
};


