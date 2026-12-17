#pragma once
#include<DxLib.h>
#include<vector>
#include<string>

#include "Animation/AnimationClip.h"
#include "Animation/Skeleton.h"
#include "Animation/PosePlayer.h"
#include "Camera/Camera.h"
#include "Common/FrameTimer.h"
#include "Document/ModelDocument.h"
#include "Edit/EditorState.h"
#include "Edit/PoseEditController.h"
#include "Input/KeyboardShortcuts.h"
#include "Input/FileDrop.h"

#include "UI/ImGuiManager.h"
#include "UI/MainMenuBar.h"
#include "UI/TimeLineView.h"
#include "UI/InspectorView.h"
#include "UI/ControlsHelp.h"
#include "UI/NotifyPanel.h"
#include "UI/QuitConfirmDialog.h"        

#include "Viewport/ViewportMouseInput.h"
#include "Viewport/BoneGizmo.h"
#include "Viewport/ViewportRenderer.h"

/// <summary>
/// アプリケーション全体
/// 1フレームの流れ:入力 → UI → ポーズの更新 → 描画
/// </summary>
class Application
{
public:
	Application(void) = default;
	~Application(void) = default;

	//DxLib・ImGuiを初期化し、初期モデルを読み込む
	bool Init(void);
	//メインループ(終了の確認で「終了する」が選ばれるまで)
	void Run(void);
	//後片付け
	void Release(void);

private:
	//---------- 1フレームの処理 ----------

	//1フレーム分の処理(下の関数を順番に呼ぶ)
	void UpdateFrame(void);
	//ショートカットキー(押されたキーを命令として受け取り、それぞれの担当に渡す)
	void HandleShortcuts(void);
	//元に戻す(redo:trueならやり直す)。戻したら、そのクリップに切り替えて姿勢を計算し直す
	void UndoOrRedo(bool redo);
	//UI(メニュー・タイムライン・インスペクター・ギズモ)を順番に呼び出す
	//戻り値:キーが変更されたか(ポーズを計算し直す必要があるか)
	bool UpdateUI(float deltaTime);
	//メニューで選ばれた操作(アニメーションの追加・書き出し)を実行する
	void HandleMenu(const MenuResult& menu);
	//今のクリップとブレンド先の中身がまだなら読み込む
	void LoadClipsInUse(void);
	//指定したクリップの中身がまだ読み込まれていなければ読み込む(遅延読み込み。読み込んだら姿勢を計算し直す)
	void EnsureClipLoaded(int clipIndex);
	//アニメーションからポーズを求め、スキニングまで行う
	void UpdatePose(bool forceResample);
	//3Dの描画(グリッド・モデル・ボーン)
	void Draw(void)const;


	//---------- 読み込み ----------
	void LoadDefaultModel(void);
	//ドラッグ＆ドロップされたFBXを読み込む
	void ProcessDroppedFiles(void);
	//モデルを読み込み、カメラ・ピン・姿勢を合わせ直す。失敗したら今のモデルはそのまま
	bool LoadParentModel(const std::string& filePath);
	//今のモデルにアニメーションを追加する(失敗したらメッセージを出す)
	void AddAnimation(const std::string& filePath);

	//---------- 書き出し ----------
	//編集したアニメーションをFBXに書き出す(allClips:全クリップか、今のクリップだけか)
	void ExportFbx(const std::string& filePath, bool allClips);// Application.h、ExportFbx の下
	//通知をJSONに書き出す(allClips:全クリップか、今のクリップだけか)
	void ExportNotifies(const std::string& filePath, bool allClips);
	//JSONファイルから通知を読み込む(同じ名前のクリップの通知を置き換える)
	void ImportNotifies(const std::string& filePath);
	HWND hWnd_ = nullptr;
	int subLightHandle_ = -1;

	ImGuiManager imguiManager_;
	TimeLineView timelineView_;
	InspectorView inspectorView_;
	NotifyPanel notifyPanel_;
	QuitConfirmDialog quitDialog_;	//終了の確認(ESC・ウィンドウの×)
	bool quitRequested_ = false;	//終了の確認で「終了する」が選ばれたか
	ViewportRenderer renderer_;	//3Dビューの描画
	PoseEditController poseEditor_;	//姿勢の編集(ギズモ・オートキー・IKのピン)
	ViewportMouseInput viewportMouse_;	//3Dビューの上でのマウス操作(ボーンの選択・ギズモの切り替え)

	Camera camera_;

	ModelDocument document_;	//編集しているモデル(スケルトン・メッシュ)と、その読み込み・書き出し

	//編集の状態(クリップ・再生・ブレンド・選択中のボーン・Undoなど)
	EditorState state_;
	bool showBones_ = true;
	bool showHelp_ = false;	//操作方法の一覧を出しているか(Tabで切り替え)
	PosePlayer posePlayer_;	//再生の状態から表示する姿勢を求める(姿勢とワールド行列を持つ)

	FrameTimer frameTimer_;	//前のフレームからの経過時間を測る
};