#pragma once
#include<string>
#include<vector>
#include<DirectXMath.h>
#include"../Animation/Skeleton.h"
#include"../Animation/AnimationClip.h"
#include"../Fbx/FbxModelLoader.h"
#include"../Fbx/FbxMeshModel.h"
#include"../Edit/EditorState.h"

/// <summary>
/// 編集しているモデル(スケルトン・メッシュ)と、その読み込み・書き出し
///
/// FBXからモデルやアニメーションを読み込み、編集したアニメーションをFBXに書き出す
/// クリップは EditorState が持つので、読み込んだクリップは EditorState に追加する
/// (メッセージの表示やカメラの位置合わせなど、画面に関わることは呼び出す側が行う)
/// </summary>
class ModelDocument
{
public:
	//後片付け(テクスチャはDxLibの機能なので、DxLib_Endより前に呼ぶ)
	void Release(void);

	/// <summary>
	/// モデル(スケルトン＋メッシュ)を読み込み、モデルに入っているアニメーションをクリップとして追加する
	/// 失敗したら、今のモデルとクリップはそのまま残す
	/// </summary>
	/// <param name="filePath">モデルのFBX(Shift-JISのパス)</param>
	/// <param name="state">クリップの追加先(成功したら、前のモデルのクリップや選択はリセットされる)</param>
	/// <returns>読み込めたか</returns>
	bool LoadModel(const std::string& filePath, EditorState& state);

	/// <summary>
	/// 今のモデルに、別のFBXのアニメーションを追加する
	/// </summary>
	/// <returns>1本以上追加できたか</returns>
	bool AddAnimation(const std::string& filePath, EditorState& state);

	/// <summary>
	/// クリップの中身がまだ読み込まれていなければ読み込む(遅延読み込み)
	/// モデルに入っているアニメーションは、最初は名前と長さだけを読んでいるため
	/// </summary>
	/// <returns>今回読み込んだか(読み込んだら、姿勢を計算し直す必要がある)</returns>
	bool EnsureClipLoaded(int clipIndex, EditorState& state);

	/// <summary>
	/// 編集したアニメーションをFBXに書き出す(中身をまだ読み込んでいないクリップは、ここで読み込む)
	/// </summary>
	/// <param name="allClips">true:全クリップ false:今のクリップだけ</param>
	/// <param name="outError">失敗したときの理由</param>
	/// <param name="outClipCount">書き出したクリップの数</param>
	/// <returns>書き出せたか</returns>
	bool Export(const std::string& filePath, bool allClips, EditorState& state,
		std::string& outError, int& outClipCount);

	//姿勢(各ボーンのワールド行列)に合わせて、メッシュの頂点を変形する
	void UpdateSkinning(const std::vector<DirectX::XMFLOAT4X4>& worldMatrices);

	//モデルを読み込んでいるか
	bool IsLoaded(void)const { return skeletonLoaded_; }
	//メッシュを読み込んでいるか
	bool HasMesh(void)const { return meshLoaded_; }
	//ボーンの親子関係とバインドポーズ
	const Skeleton& GetSkeleton(void)const { return skeleton_; }
	//メッシュ(描画やカメラの位置合わせに使う)
	const FbxMeshModel& GetMesh(void)const { return mesh_; }

private:
	//読み込んだクリップに名前を付けて追加し、最初の1本を先頭から再生する
	void AddClips(std::vector<AnimationClip>&& clips, const std::string& filePath, EditorState& state);

	FbxModelLoader loader_;		//FBXの読み込み(モデルのシーンを持ち続け、遅延読み込みに使う)
	Skeleton skeleton_;			//ボーンの親子関係とバインドポーズ
	FbxMeshModel mesh_;			//スキンメッシュ
	std::string modelPath_;		//読み込んだモデルのFBX(書き出しのときに座標系と単位を合わせるために開く)
	bool skeletonLoaded_ = false;	//モデルを読み込んでいるか
	bool meshLoaded_ = false;		//メッシュを読み込んでいるか
};
