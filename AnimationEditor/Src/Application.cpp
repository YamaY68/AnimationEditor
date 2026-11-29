#include "Application.h"
#include<imgui.h>
#include<filesystem>
#include<algorithm>
#include<cctype>
#include<cmath>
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

	//---------- ボーンの選択 ----------
	constexpr float kBonePickRadiusPx = 12.0f;	//クリックで関節を選べる距離(画面上のピクセル)
	constexpr float kBoneLinePickRadiusPx = 6.0f;	//クリックでラインを選べる距離(画面上のピクセル)

	//---------- その他 ----------
	//1フレームの経過時間の上限(秒)
	//(ブレークポイントで止めたときや、ウィンドウをドラッグしている間に時間が大きく飛ばないように)
	constexpr float kMaxDeltaTime = 0.1f;
	constexpr float kMicroSecondsToSeconds = 1.0e-6f;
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
	while (ProcessMessage() == 0 && CheckHitKey(KEY_INPUT_ESCAPE) == 0)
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
	//(決め打ちの1/60秒だと、DebugとReleaseなど処理の速さが違うと再生速度が変わってしまうため)
	const LONGLONG now = GetNowHiPerformanceCount();
	const float elapsed = (lastFrameTime_ > 0) ? static_cast<float>(now - lastFrameTime_) * kMicroSecondsToSeconds : 0.0f;
	const float deltaTime = (std::min)(elapsed, kMaxDeltaTime);	//(std::min)と括弧で囲むのは、Windowsのminマクロと区別するため
	lastFrameTime_ = now;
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
		UpdateHoveredBone();
		HandleBonePicking();
		HandleGizmoToggleClick();
	}
	Render();

	imguiManager_.EndFrame();
	ScreenFlip();
}



void Application::HandleShortcuts(void)
{
	const ImGuiIO& io = ImGui::GetIO();
	//文字入力中はショートカットを無効にする
	if (io.WantTextInput) return;

	//Tabキー：操作方法の一覧の表示の切り替え
	if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Tab, false))
	{
		showHelp_ = !showHelp_;
	}


	//Bキー：ボーン表示の切り替え
	if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_B, false))
	{
		showBones_ = !showBones_;
	}

	//ギズモの切り替え(ドラッグ中は切り替えない)
//W:移動 E:回転 X:ローカル/ワールド
	if (!io.KeyCtrl && !boneGizmo_.IsUsing())
	{
		if (ImGui::IsKeyPressed(ImGuiKey_W, false)) boneGizmo_.SetOperation(BoneGizmo::Operation::Translate);
		if (ImGui::IsKeyPressed(ImGuiKey_E, false)) boneGizmo_.SetOperation(BoneGizmo::Operation::Rotate);
		if (ImGui::IsKeyPressed(ImGuiKey_I, false)) boneGizmo_.SetOperation(BoneGizmo::Operation::IK);
		if (ImGui::IsKeyPressed(ImGuiKey_X, false)) boneGizmo_.ToggleSpace();
	}
	//P:選択中の先端ボーンをピン留め・解除(IKのチェーンが作れるボーンだけ)
	if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_P, false))
	{
		const int bone = state_.selectedBoneIndex;
		int rootBone = -1;
		int midBone = -1;
		if (TwoBoneIK::FindChain(document_.GetSkeleton(), bone, rootBone, midBone))
		{
			ikPins_.Toggle(bone, posePlayer_.GetWorldMatrices());
		}
	}

	//Ctrl+Z：元に戻す　Ctrl+Y / Ctrl+Shift+Z：やり直す
	if (!io.KeyCtrl) return;
	const bool undo = ImGui::IsKeyPressed(ImGuiKey_Z) && !io.KeyShift;
	const bool redo = ImGui::IsKeyPressed(ImGuiKey_Y) || (ImGui::IsKeyPressed(ImGuiKey_Z) && io.KeyShift);

	int clipIndex = state_.currentClipIndex;
	bool changed = false;
	if (undo)      changed = state_.undoStack.Undo(state_.clips, clipIndex);
	else if (redo) changed = state_.undoStack.Redo(state_.clips, clipIndex);

	if (changed)
	{
		//戻した操作のクリップに切り替え、ポーズを計算し直す
		state_.currentClipIndex = clipIndex;
		posePlayer_.MarkDirty();
	}
}

bool Application::UpdateUI(float deltaTime)
{
	//メニュー
	const MenuResult menu = MainMenuBar::Draw(hWnd_);
	if (menu.action == MenuAction::AddAnimation)
	{
		AddAnimation(menu.filePath);
	}

	else if (menu.action == MenuAction::ExportCurrentClip || menu.action == MenuAction::ExportAllClips)
	{
		ExportFbx(menu.filePath, menu.action == MenuAction::ExportAllClips);
	}

	//操作方法の一覧(モデルが無いときも出せるように、ここで描く)
	ControlsHelp::Draw(showHelp_, imguiManager_.GetJapaneseFont());


	//タイムライン(再生時刻が進む。キーを移したり消したりしたらtrue)
	const bool timelineKeyEdited = timelineView_.Draw(state_, deltaTime);


	//クリップが替わったら、ピンを外す(前のクリップの姿勢で置いたピンなので)
	if (state_.currentClipIndex != pinnedClipIndex_)
	{
		ikPins_.Clear();
		pinnedClipIndex_ = state_.currentClipIndex;
	}

	//タイムラインで選ばれたクリップ(とブレンド先)の中身がまだなら、ここで読み込む
//(インスペクターが元の動きを使うので、インスペクターより前に読み込んでおく)
	EnsureClipLoaded(state_.currentClipIndex);
	if (state_.blend.enabled)
	{
		EnsureClipLoaded(state_.blend.targetClipIndex);
	}

	//インスペクター(モデルが無いときは編集するものが無いので出さない)
	if (!document_.IsLoaded()) return false;
	const Skeleton& skeleton = document_.GetSkeleton();
	Pose& pose = posePlayer_.GetPose();	//表示している姿勢(インスペクター・ギズモ・IKで書き換える)
	const InspectorResult inspector = inspectorView_.Draw(skeleton, pose, state_);
	bool poseEdited = inspector.poseEdited;
	bool keyEdited = inspector.keyEdited;

	//ギズモ(ボーン表示中だけ、選択中のボーンに出す)
	//IKのときは、根元・中間・先端の3本が書き換わる
	const int gizmoBone = showBones_ ? state_.selectedBoneIndex : -1;
	//ピンにポールが固a定されていれば、ギズモもその位置を使う
	const IKPin* gizmoPin = ikPins_.Find(gizmoBone);
	const DirectX::XMFLOAT3* pinnedPole = (gizmoPin != nullptr && gizmoPin->hasPole) ? &gizmoPin->polePosition : nullptr;
	const std::vector<int> gizmoEdited = boneGizmo_.Draw(skeleton, posePlayer_.GetWorldMatrices(), pose, gizmoBone, pinnedPole);
	for (int bone : gizmoEdited)
	{
		poseEdited = true;
		if (PoseEdit::OnPoseChanged(pose[bone], bone, skeleton, state_))
		{
			keyEdited = true;
		}
	}

	//ピン留めした先端をIKで動かしたら、ピンもそこへ移す(ポールを動かしたら、ピンにポールを持たせる)
	if (!gizmoEdited.empty()
		&& boneGizmo_.GetOperation() == BoneGizmo::Operation::IK
		&& ikPins_.Has(gizmoBone))
	{
		if (boneGizmo_.GetIKMode() == BoneGizmo::IKMode::Pole)
		{
			ikPins_.SetPole(gizmoBone, boneGizmo_.GetIKPolePosition());
		}
		else
		{
			ikPins_.Set(gizmoBone, boneGizmo_.GetIKTargetPosition(), boneGizmo_.GetIKTargetRotation());
		}
	}

	//姿勢をいじったら、ピン留めした先端がその場に残るように解き直す
	if (poseEdited && !ikPins_.IsEmpty())
	{
		for (int bone : ikPins_.Apply(skeleton, pose))
		{
			if (PoseEdit::OnPoseChanged(pose[bone], bone, skeleton, state_))
			{
				keyEdited = true;
			}
		}
	}

	//ドラッグが終わったら、次の編集で新しくUndoの履歴を積めるようにする
	if (!ImGui::IsAnyItemActive() && !boneGizmo_.IsUsing())
	{
		state_.editRecorded = false;
	}

	//姿勢をいじったら再生を止める(再生中だと次のフレームで上書きされるため)
	if (poseEdited)
	{
		state_.playback.isPlaying = false;
	}

	return keyEdited || timelineKeyEdited;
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

void Application::Render(void) const
{
	//描画に必要なものを渡して、3Dビューを描く(描画は ViewportRenderer に任せる)
	const ViewportScene scene{
		.skeleton = document_.GetSkeleton(),
		.mesh = document_.GetMesh(),
		.worldMatrices = posePlayer_.GetWorldMatrices(),
		.pins = ikPins_.GetPins(),
		.skeletonLoaded = document_.IsLoaded(),
		.meshLoaded = document_.HasMesh(),
		.showBones = showBones_,
		.selectedBone = state_.selectedBoneIndex,
		.hoveredBone = hoveredBoneIndex_,
		.polePosition = boneGizmo_.IsIKActive() ? &boneGizmo_.GetIKPolePosition() : nullptr,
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
	//DxLibが受け取ったファイルを1つずつ取り出す(取り出したものはDxLib側のリストから消える)
	char path[MAX_PATH];
	while (GetDragFilePath(path, sizeof(path)) == 0)
	{
		//拡張子は小文字にそろえて比較する(.FBX や .Fbx も受け付ける)
		std::string ext = std::filesystem::path(path).extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

		if (ext != ".fbx")
		{
			MessageBoxA(hWnd_, ("FBXファイル(.fbx)をドロップしてください\n" + std::string(path)).c_str(),
				"AnimationEditor", MB_OK | MB_ICONWARNING);
			continue;
		}
		//失敗したら理由がわかるように、画面にも出す(以前はデバッグ出力だけで、何も起きないように見えていた)
		if (!LoadParentModel(path))
		{
			MessageBoxA(hWnd_, ("モデルを読み込めませんでした\n" + std::string(path)).c_str(),
				"AnimationEditor", MB_OK | MB_ICONERROR);
		}
	}
}

bool Application::LoadParentModel(const std::string& filePath)
{
	//モデルとクリップの読み込みは ModelDocument に任せる(失敗したら今のモデルはそのまま)
	if (!document_.LoadModel(filePath, state_)) return false;

	//モデルが替わったので、画面に関わる状態を合わせ直す
	ikPins_.Clear();							//ピンのボーン番号は前のモデルのものなので外す
	FrameCameraToModel();						//モデルの大きさはモデルごとに違うので、カメラを合わせ直す
	posePlayer_.Reset(document_.GetSkeleton());	//バインドポーズを表示する
	return true;
}

void Application::FrameCameraToModel(void)
{
	DirectX::XMFLOAT3 minPos, maxPos;
	if (!document_.GetMesh().GetBindBounds(minPos, maxPos)) return;

	//モデルを囲む箱の中心と、箱の対角線の半分(＝箱がすっぽり入る球の半径)
	const VECTOR center = VGet(
		(minPos.x + maxPos.x) * 0.5f,
		(minPos.y + maxPos.y) * 0.5f,
		(minPos.z + maxPos.z) * 0.5f);
	const float dx = maxPos.x - minPos.x;
	const float dy = maxPos.y - minPos.y;
	const float dz = maxPos.z - minPos.z;
	const float radius = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.5f;

	camera_.Frame(center, radius);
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

void Application::UpdateHoveredBone(void)
{
	hoveredBoneIndex_ = -1;

	//ボーンを表示していない・UIの上・ギズモの上では、ボーンに重なっていない扱いにする
	if (!showBones_) return;
	if (imguiManager_.WantCaptureMouse()) return;
	if (boneGizmo_.IsHovered() || boneGizmo_.IsUsing()) return;

	int mouseX, mouseY;
	GetMousePoint(&mouseX, &mouseY);

	hoveredBoneIndex_ = BonePicker::Pick(document_.GetSkeleton(), posePlayer_.GetWorldMatrices(),
		static_cast<float>(mouseX), static_cast<float>(mouseY),
		kBonePickRadiusPx, kBoneLinePickRadiusPx);
}

void Application::HandleBonePicking(void)
{
	//ボーンを表示していない・UIを操作している・ギズモの上・クリックしていないときは何もしない
	if (!showBones_) return;
	if (imguiManager_.WantCaptureMouse()) return;
	if (boneGizmo_.IsHovered() || boneGizmo_.IsUsing()) return;
	if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;

	//カーソルが重なっているボーンを選ぶ(無ければ-1になり、選択が外れる)
	state_.selectedBoneIndex = hoveredBoneIndex_;
}

void Application::HandleGizmoToggleClick(void)
{
	//ボーンを選んでいない・UIを操作している・ギズモをドラッグ中なら何もしない
	if (!showBones_ || state_.selectedBoneIndex < 0) return;
	if (imguiManager_.WantCaptureMouse()) return;
	if (boneGizmo_.IsUsing()) return;

	//右ボタンを離した瞬間だけ判定する
	if (!ImGui::IsMouseReleased(ImGuiMouseButton_Right)) return;
	//押してから離すまでにマウスが動いていたら、カメラの回転なので切り替えない
	//(MouseDragMaxDistanceSqr:押している間に動いた最大距離の2乗)
	const ImGuiIO& io = ImGui::GetIO();
	const float threshold = io.MouseDragThreshold;
	if (io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] >= threshold * threshold) return;
	boneGizmo_.ToggleOperation();
}