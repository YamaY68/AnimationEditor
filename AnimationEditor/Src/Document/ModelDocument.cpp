#include "ModelDocument.h"
#include<filesystem>
#include<utility>
#include"../Fbx/FbxAnimationExporter.h"

void ModelDocument::Release(void)
{
	mesh_.ReleaseTextures();
	loader_.Finalize();
}

bool ModelDocument::LoadModel(const std::string& filePath, EditorState& state)
{
	//一時変数に読み込み、全部成功したときだけ入れ替える(失敗しても今のモデルが残るように)
	Skeleton newSkeleton;
	FbxMeshModel newMesh;

	if (!loader_.LoadSkeleton(filePath, newSkeleton))
	{
		return false;
	}
	newSkeleton.ComputeInverseBindMatrices();

	if (!loader_.LoadMeshWithSkinning(filePath, newSkeleton, newMesh))
	{
		return false;
	}

	skeleton_ = std::move(newSkeleton);
	mesh_ = std::move(newMesh);	//古いテクスチャはムーブ代入の中で解放される
	modelPath_ = filePath;
	skeletonLoaded_ = true;
	meshLoaded_ = true;

	//モデルが替わったので、クリップ・選択・Undoなどをリセットする
	state.ResetForNewModel();

	//モデルのFBXにアニメーションが入っていれば、クリップとして追加する
	//(ここでは名前と長さだけ。中身は、そのクリップが選ばれたときに EnsureClipLoaded で読み込む)
	std::vector<AnimationClip> embeddedClips;
	if (loader_.ListEmbeddedAnimations(embeddedClips) > 0)
	{
		AddClips(std::move(embeddedClips), filePath, state);
	}
	return true;
}

bool ModelDocument::AddAnimation(const std::string& filePath, EditorState& state)
{
	if (!skeletonLoaded_ || filePath.empty()) return false;

	std::vector<AnimationClip> newClips;
	if (loader_.LoadAnimations(filePath, skeleton_, newClips) == 0) return false;

	AddClips(std::move(newClips), filePath, state);
	return true;
}

bool ModelDocument::EnsureClipLoaded(int clipIndex, EditorState& state)
{
	if (!state.IsValidClipIndex(clipIndex)) return false;

	AnimationClip& clip = state.clips[clipIndex];
	if (clip.isLoaded_) return false;

	if (!loader_.LoadEmbeddedAnimation(skeleton_, clip))
	{
		OutputDebugStringA(("[Load] アニメーションの読み込み失敗: " + clip.name_ + "\n").c_str());
	}
	//失敗しても読み込み済みにする(毎フレーム読み込みを試して重くならないように)
	clip.isLoaded_ = true;
	return true;
}

bool ModelDocument::Export(const std::string& filePath, bool allClips, EditorState& state,
	std::string& outError, int& outClipCount)
{
	outClipCount = 0;
	if (!skeletonLoaded_ || filePath.empty())
	{
		outError = "モデルが読み込まれていません";
		return false;
	}

	//書き出すクリップを集める(中身をまだ読み込んでいないクリップは、ここで読み込む)
	std::vector<const AnimationClip*> clips;
	for (int i = 0; i < static_cast<int>(state.clips.size()); ++i)
	{
		if (!allClips && i != state.currentClipIndex) continue;
		EnsureClipLoaded(i, state);
		clips.push_back(&state.clips[i]);
	}

	if (!FbxAnimationExporter::Export(modelPath_, filePath, skeleton_, clips, outError)) return false;
	outClipCount = static_cast<int>(clips.size());
	return true;
}

void ModelDocument::UpdateSkinning(const std::vector<DirectX::XMFLOAT4X4>& worldMatrices)
{
	if (!meshLoaded_) return;
	mesh_.UpdateSkinning(skeleton_, worldMatrices);
}

void ModelDocument::AddClips(std::vector<AnimationClip>&& clips, const std::string& filePath, EditorState& state)
{
	if (clips.empty()) return;

	//1本だけならファイル名、複数あれば「ファイル名/AnimStack名」にする
	//(AnimStack名は"Take 001"や"mixamo.com"のように、どのファイルでも同じことが多いため)
	const std::string fileName = std::filesystem::path(filePath).stem().string();
	const bool hasMultiple = clips.size() > 1;

	//追加した最初のクリップを選択できるよう、追加前の数を覚えておく
	const int firstNewIndex = static_cast<int>(state.clips.size());
	for (AnimationClip& clip : clips)
	{
		clip.name_ = hasMultiple ? (fileName + "/" + clip.name_) : fileName;
		state.clips.push_back(std::move(clip));
	}

	//追加した最初のクリップを、先頭から再生する
	state.currentClipIndex = firstNewIndex;
	state.playback.time = 0.0f;
}
