#include "Application.h"
#include<imgui.h>
#include "Document/NotifyExporter.h"
#include "Document/NotifyImporter.h"

namespace
{
	//---------- ウィンドウ ----------
	constexpr int kScreenWidth = 1600;
	constexpr int kScreenHeight = 900;
	constexpr int kColorBitDepth = 32;

	//---------- カメラ ----------
	constexpr float kCameraNear = 1.0f;
	constexpr float kCameraFar = 3000.0f;
	constexpr VECTOR kDefaultCameraTarget = { 0.0f, 90.0f, 0.0f };
	constexpr float kDefaultCameraDistance = 180.0f;

	//---------- ライト ----------
	constexpr VECTOR kFillLightDirection = { 0.0f, 0.5f, -1.0f };	//補助ライト(影になる側を少し明るくする)の向き

	//---------- その他 ----------
	const char* const kDefaultModelPath = "Data/DefaultModel1.fbx";
}

//=============================================================
// 初期化・メインループ・後片付け
//=============================================================

bool Application::Init(void)
{
	ChangeWindowMode(TRUE);
	SetGraphMode(kScreenWidth, kScreenHeight, kColorBitDepth);
	SetMainWindowText("AnimationEditor");
	SetUseDirect3DVersion(DX_DIRECT3D_11);

	if (DxLib_Init() == -1) return false;

	SetDragFileValidFlag(TRUE);	//ファイルのドラッグ＆ドロップを受け付ける
	SetWindowUserCloseEnableFlag(FALSE);	//ウィンドウの×で、すぐに閉じない(終了の確認を出すため)
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseZBuffer3D(TRUE);
	SetWriteZBuffer3D(TRUE);
	SetCameraNearFar(kCameraNear, kCameraFar);
	SetUseLighting(TRUE);

	//補助ライト
	subLightHandle_ = CreateDirLightHandle(kFillLightDirection);
	SetLightDifColorHandle(subLightHandle_, GetColorF(0.4f, 0.4f, 0.45f, 1.0f));
	SetLightEnableHandle(subLightHandle_, TRUE);

	hWnd_ = reinterpret_cast<HWND>(GetMainWindowHandle());
	if (!imguiManager_.Initialize(hWnd_))
	{
		DxLib_End();
		return false;
	}

	camera_.SetTarget(kDefaultCameraTarget);
	camera_.SetDistance(kDefaultCameraDistance);

	LoadDefaultModel();
	return true;
}

void Application::Run(void)
{
	//ESCやウィンドウの×では、すぐに終了せず確認を出す(HandleShortcuts)
	while (ProcessMessage() == 0 && !quitRequested_)
	{
		UpdateFrame();
	}
}

void Application::Release(void)
{
	//テクスチャはDxLibの機能なので、DxLib_Endより前に解放する
	document_.Release();
	DeleteLightHandle(subLightHandle_);
	imguiManager_.Finalize();
	DxLib_End();
}

//=============================================================
// 1フレームの処理
//=============================================================

void Application::UpdateFrame(void)
{
	//前のフレームから実際に経過した時間(秒)
	const float deltaTime = frameTimer_.Tick();

	ClearDrawScreen();
	ProcessDroppedFiles();

	imguiManager_.BeginFrame();
	HandleShortcuts();

	//ImGuiのウィンドウを操作しているときは、カメラを動かさない
	camera_.Update(!imguiManager_.WantCaptureMouse());
	camera_.ApplyToDxLib();

	//UI → ポーズ → 描画 の順に処理する
	//(UIで再生時刻・クリップの選択・姿勢の編集が変わるので、それを反映してからポーズを求める)
	const bool keyEdited = UpdateUI(deltaTime);
	if (document_.IsLoaded())
	{
		UpdatePose(keyEdited);
		//3Dビューの上でのマウス操作(ボーンの選択・ギズモの切り替え)
		viewportMouse_.Update(document_.GetSkeleton(), posePlayer_.GetWorldMatrices(), state_,
			poseEditor_.GetGizmo(), showBones_, imguiManager_.WantCaptureMouse());
	}
	Draw();

	imguiManager_.EndFrame();
	ScreenFlip();
}



void Application::HandleShortcuts(void)
{
	//押されたショートカットを命令の一覧として受け取り、それぞれの担当に渡す
	const ShortcutCommands commands = KeyboardShortcuts::Read(poseEditor_.GetGizmo().IsUsing());

	//表示の切り替え
	if (commands.toggleHelp)  showHelp_ = !showHelp_;
	if (commands.toggleBones) showBones_ = !showBones_;

	//ギズモの切り替え
	BoneGizmo& gizmo = poseEditor_.GetGizmo();
	if (commands.gizmoOperation) gizmo.SetOperation(*commands.gizmoOperation);
	if (commands.toggleGizmoSpace) gizmo.ToggleSpace();

	//選択中の先端ボーンのピン留め・解除(IKのチェーンが作れるボーンだけ)
	if (commands.togglePin)
	{
		poseEditor_.TogglePin(document_.GetSkeleton(), state_.selectedBoneIndex, posePlayer_.GetWorldMatrices());
	}

	//元に戻す・やり直す
	if (commands.undo)      UndoOrRedo(false);
	else if (commands.redo) UndoOrRedo(true);

	//ESC・ウィンドウの×:すぐに終了せず、確認を出す
	//(GetWindowUserCloseFlagの引数TRUE:読んだら「×が押された」状態を戻す)
	if (commands.requestQuit || GetWindowUserCloseFlag(TRUE))
	{
		quitDialog_.Open();
	}
}

void Application::UndoOrRedo(bool redo)
{
	int clipIndex = state_.currentClipIndex;
	const bool changed = redo
		? state_.undoStack.Redo(state_.clips, clipIndex)
		: state_.undoStack.Undo(state_.clips, clipIndex);
	if (!changed) return;

	//戻した操作のクリップに切り替え、姿勢を計算し直す
	state_.currentClipIndex = clipIndex;
	posePlayer_.MarkDirty();
}

bool Application::UpdateUI(float deltaTime)
{
	//メニュー(選ばれた操作を実行する)と操作説明
	HandleMenu(MainMenuBar::Draw(hWnd_));
	ControlsHelp::Draw(showHelp_, imguiManager_.GetJapaneseFont());
	//終了の確認(「終了する」が選ばれたら、このフレームの最後でメインループを抜ける)
	if (quitDialog_.Draw(imguiManager_.GetJapaneseFont()))
	{
		quitRequested_ = true;
	}

	//タイムライン(再生時刻が進む。キーを移したり消したりしたらtrue)
	const bool timelineKeyEdited = timelineView_.Draw(state_, deltaTime);

	//タイムラインでクリップが替わったら、ピンを外す
	poseEditor_.SyncClip(state_.currentClipIndex);
	//使っているクリップの中身を読み込む(インスペクターが元の動きを使うので、インスペクターより前に)
	LoadClipsInUse();

	//ここから下は、モデルが無いときは編集するものが無いので出さない
	if (!document_.IsLoaded()) return false;
	const Skeleton& skeleton = document_.GetSkeleton();
	Pose& pose = posePlayer_.GetPose();	//表示している姿勢(インスペクター・ギズモ・IKで書き換える)

	// Application.cpp の UpdateUI、インスペクターの直前
	//通知(当たり判定・足音など)の追加・編集
	notifyPanel_.Draw(state_, imguiManager_.GetJapaneseFont());

	//インスペクター(ボーンの選択・姿勢の数値の編集・キーの操作)
	const InspectorResult inspector = inspectorView_.Draw(skeleton, pose, state_);

	//ギズモでの編集・オートキー・IKのピン(ギズモはボーン表示中だけ、選択中のボーンに出す)
	const int gizmoBone = showBones_ ? state_.selectedBoneIndex : -1;
	const bool poseKeyEdited = poseEditor_.Update(skeleton, posePlayer_.GetWorldMatrices(), pose,
		state_, gizmoBone, inspector.poseEdited);

	return timelineKeyEdited || inspector.keyEdited || poseKeyEdited;
}

void Application::HandleMenu(const MenuResult& menu)
{
	switch (menu.action)
	{
	case MenuAction::AddAnimation:
		AddAnimation(menu.filePath);
		break;
	case MenuAction::ExportCurrentClip:
		ExportFbx(menu.filePath, false);
		break;
	case MenuAction::ExportAllClips:
		ExportFbx(menu.filePath, true);
		break;
	case MenuAction::ExportNotifiesCurrent:
		ExportNotifies(menu.filePath, false);
		break;
	case MenuAction::ExportNotifiesAll:
		ExportNotifies(menu.filePath, true);
		break;
	case MenuAction::ImportNotifies:
		ImportNotifies(menu.filePath);
		break;

	case MenuAction::None:
		break;
	}
}

void Application::LoadClipsInUse(void)
{
	//中身をまだ読み込んでいなければ読み込む(モデルに入っているアニメーションは遅延読み込みのため)
	EnsureClipLoaded(state_.currentClipIndex);
	if (state_.blend.enabled)
	{
		EnsureClipLoaded(state_.blend.targetClipIndex);
	}
}

void Application::EnsureClipLoaded(int clipIndex)
{
	//中身を読み込んだら、姿勢を計算し直す
	if (document_.EnsureClipLoaded(clipIndex, state_))
	{
		posePlayer_.MarkDirty();
	}
}

void Application::UpdatePose(bool forceResample)
{
	//姿勢を求め(計算し直すかの判定も含めて PosePlayer に任せる)、それに合わせてメッシュを変形する
	posePlayer_.Update(document_.GetSkeleton(), state_, forceResample);
	document_.UpdateSkinning(posePlayer_.GetWorldMatrices());
}

//=============================================================
// 描画
//=============================================================

void Application::Draw(void) const
{
	//描画に必要なものを渡して、3Dビューを描く(描画は ViewportRenderer に任せる)
	const ViewportScene scene{
		.skeleton = document_.GetSkeleton(),
		.mesh = document_.GetMesh(),
		.worldMatrices = posePlayer_.GetWorldMatrices(),
		.pins = poseEditor_.GetPins(),
		.skeletonLoaded = document_.IsLoaded(),
		.meshLoaded = document_.HasMesh(),
		.showBones = showBones_,
		.selectedBone = state_.selectedBoneIndex,
		.hoveredBone = viewportMouse_.GetHoveredBone(),
		.polePosition = poseEditor_.GetDisplayPolePosition(),
	};
	renderer_.Draw(scene);
}

//=============================================================
// 読み込み
//=============================================================

void Application::LoadDefaultModel(void)
{
	LoadParentModel(kDefaultModelPath);
}

void Application::ProcessDroppedFiles(void)
{
	//ドロップされたFBXをモデルとして読み込む(失敗したら理由がわかるように、メッセージを出す)
	for (const std::string& path : FileDrop::TakeDroppedFiles())
	{
		if (!FileDrop::IsFbxFile(path))
		{
			MessageBoxA(hWnd_, ("FBXファイル(.fbx)をドロップしてください\n" + path).c_str(),
				"AnimationEditor", MB_OK | MB_ICONWARNING);
			continue;
		}
		if (!LoadParentModel(path))
		{
			MessageBoxA(hWnd_, ("モデルを読み込めませんでした\n" + path).c_str(),
				"AnimationEditor", MB_OK | MB_ICONERROR);
		}
	}
}

bool Application::LoadParentModel(const std::string& filePath)
{
	//モデルとクリップの読み込みは ModelDocument に任せる(失敗したら今のモデルはそのまま)
	if (!document_.LoadModel(filePath, state_)) return false;

	//モデルが替わったので、画面に関わる状態を合わせ直す

	//ピンのボーン番号は前のモデルのものなので外す
	poseEditor_.ClearPins();

	//モデルの大きさはモデルごとに違うので、モデル全体が見えるようにカメラを合わせる
	DirectX::XMFLOAT3 minPos, maxPos;
	if (document_.GetMesh().GetBindBounds(minPos, maxPos))
	{
		camera_.FrameBox(minPos, maxPos);
	}

	//バインドポーズを表示する
	posePlayer_.Reset(document_.GetSkeleton());
	return true;
}

void Application::AddAnimation(const std::string& filePath)
{
	//モデルが無いときは、追加する先が無いので何もしない
	if (!document_.IsLoaded() || filePath.empty()) return;

	//読み込みは ModelDocument に任せ、追加できたら姿勢を計算し直す
	if (document_.AddAnimation(filePath, state_))
	{
		posePlayer_.MarkDirty();
		return;
	}
	MessageBoxA(hWnd_, ("アニメーションを読み込めませんでした\n" + filePath).c_str(),
		"AnimationEditor", MB_OK | MB_ICONERROR);
}

void Application::ExportFbx(const std::string& filePath, bool allClips)
{
	//モデルが無いときは、書き出すものが無いので何もしない
	if (!document_.IsLoaded() || filePath.empty()) return;

	//書き出しは ModelDocument に任せ、結果をメッセージで知らせる
	std::string error;
	int clipCount = 0;
	if (document_.Export(filePath, allClips, state_, error, clipCount))
	{
		const std::string message = "書き出しました(" + std::to_string(clipCount) + "クリップ)\n" + filePath;
		MessageBoxA(hWnd_, message.c_str(), "Export FBX", MB_OK | MB_ICONINFORMATION);
	}
	else
	{
		MessageBoxA(hWnd_, error.c_str(), "Export FBX", MB_OK | MB_ICONERROR);
	}
}

void Application::ExportNotifies(const std::string& filePath, bool allClips)
{
	if (filePath.empty()) return;

	//書き出すクリップ(今のクリップだけなら、それ1つだけの一覧を作る)
	std::vector<AnimationClip> currentOnly;
	if (!allClips)
	{
		const AnimationClip* clip = state_.GetActiveClip();
		if (clip == nullptr) return;
		currentOnly.push_back(*clip);
	}
	const std::vector<AnimationClip>& clips = allClips ? state_.clips : currentOnly;

	//書き出しは NotifyExporter に任せ、結果をメッセージで知らせる
	std::string error;
	if (NotifyExporter::Export(filePath, clips, error))
	{
		const std::string message = "通知を書き出しました(" + std::to_string(clips.size()) + "クリップ)\n" + filePath;
		MessageBoxA(hWnd_, message.c_str(), "Export Notifies", MB_OK | MB_ICONINFORMATION);
	}
	else
	{
		MessageBoxA(hWnd_, error.c_str(), "Export Notifies", MB_OK | MB_ICONERROR);
	}
}

void Application::ImportNotifies(const std::string& filePath)
{
	if (filePath.empty()) return;

	//読み込みは NotifyImporter に任せ、結果をメッセージで知らせる
	int appliedClips = 0;
	std::vector<std::string> skippedNames;
	std::string error;
	if (!NotifyImporter::Import(filePath, state_, appliedClips, skippedNames, error))
	{
		MessageBoxA(hWnd_, error.c_str(), "Import Notifies", MB_OK | MB_ICONERROR);
		return;
	}

	std::string message = "通知を読み込みました(" + std::to_string(appliedClips) + "クリップ)\n" + filePath;
	if (!skippedNames.empty())
	{
		//同じ名前のクリップが無かったものを知らせる
		message += "\n\n同じ名前のクリップが無いため、読み込まなかったもの:";
		for (const std::string& name : skippedNames)
		{
			message += "\n  " + name;
		}
	}
	MessageBoxA(hWnd_, message.c_str(), "Import Notifies",
		MB_OK | (skippedNames.empty() ? MB_ICONINFORMATION : MB_ICONWARNING));
}
