#pragma once
#include<string>
#include<vector>
#include<fbxsdk.h>
#include<unordered_set>
#include<unordered_map>
//FBX SDKはDLL版を使う(静的リンク版の.libは100MB以上あり、GitHubに入れられないため)
//DebugとReleaseでライブラリのフォルダを分けているので(.vcxprojの追加のライブラリディレクトリ)、名前はどちらも同じ
//実行にはexeの隣にlibfbxsdk.dllが必要(ビルド後に自動でコピーする)
//(FBXSDK_SHAREDは.vcxprojで定義している。DLLから関数を読み込む形にするため)
#pragma comment(lib, "libfbxsdk.lib")

// Windows 標準ライブラリ
#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "bcrypt.lib")

#include "../Animation/Skeleton.h"
#include "../Animation/AnimationClip.h"
#include "FbxMeshModel.h"

class FbxModelLoader
{
public:
	FbxModelLoader(void);
	~FbxModelLoader(void);

	bool Initialize(void);
	void Finalize(void);
	//FBXファイルからボーン階層を読み込む
	bool LoadSkeleton(const std::string& filePath, Skeleton& outSkeleton);
	//LoadSkeletonで開いたモデルのシーンから、スキンメッシュとボーンの重みを読み込む
	//(各ボーンの逆バインド行列もskeletonに保存する)
	bool LoadMeshWithSkinning(Skeleton& skeleton, FbxMeshModel& outMeshModel);

	//FBXファイルに入っているアニメーションを全部読み込む(AnimStack1つにつき1クリップ)
	//戻り値:読み込めたクリップの数
	int LoadAnimations(const std::string& filePath, const Skeleton& skeleton, std::vector<AnimationClip>& outClips);

	//モデルのFBXに入っているアニメーションの「名前と長さ」だけを読み込む(中身はまだ読まない)
	//中身はクリップが選ばれたときに、LoadEmbeddedAnimationで読み込む
	//戻り値:見つかったクリップの数
	int ListEmbeddedAnimations(std::vector<AnimationClip>& outClips);

	//ListEmbeddedAnimationsで作ったクリップの中身(元の動き)を読み込む
	//モデルを読み込み直したあとなど、読み込み元のシーンがもう無ければfalse
	bool LoadEmbeddedAnimation(const Skeleton& skeleton, AnimationClip& inOutClip); 
private:
	//ボーンとして扱うノードを集める
	//(スケルトン属性のノード＋スキンが参照しているノード＋それらの祖先)
	std::unordered_set<FbxNode*> CollectBoneNodes(FbxScene* scene)const;

	//シーンノードを深さ優先操作してスケルトン階層を構築
	void ProcessSkeletonHierarchy(FbxNode* node, int parentIndex,
		const std::unordered_set<FbxNode*>& boneNodes, Skeleton& outSkeleton);

	//ノードに一番近いボーン(自分自身か祖先)の番号を探す(無ければ-1)
	int FindNearestBone(FbxNode* node)const;

	//---------- メッシュの読み込み ----------
	static constexpr int kMaxBoneInfluences = 4;		//1頂点が影響を受けるボーンの最大数
	static constexpr float kMinTotalWeight = 0.0001f;	//重みの合計がこれより小さければ、正規化しない(0で割らないため)

	//コントロールポイント1つ分の、影響を受けるボーン(重みが大きい順に最大4本)
	struct VertexWeights
	{
		int indices[kMaxBoneInfluences] = { -1, -1, -1, -1 };			//ボーンの番号(-1:なし)
		float weights[kMaxBoneInfluences] = { 0.0f, 0.0f, 0.0f, 0.0f };	//重み
	};

	//メッシュ1つ分を、頂点とサブメッシュとしてoutMeshModelに追加する
	void AppendMesh(FbxNode* node, Skeleton& skeleton, FbxMeshModel& outMeshModel,
		std::unordered_map<FbxVideo*, int>& textureCache);
	//スキンから、コントロールポイントごとのボーンの重みを集め、各ボーンの逆バインド行列を保存する
	//戻り値:スキンの数(0ならスキンの無いメッシュ)
	int CollectSkinWeights(FbxMesh* mesh, Skeleton& skeleton, std::vector<VertexWeights>& outWeights)const;
	//スキンの無いメッシュの全頂点を、一番近い親ボーンに重み1で割り当てる
	void AssignRigidWeights(FbxNode* node, std::vector<VertexWeights>& inOutWeights)const;
	//ボーンの重みを1つ追加する(重みが大きい順に、上位4本までを残す)
	static void AddBoneWeight(VertexWeights& inOutWeights, int boneIndex, float weight);
	//ポリゴンの角1つ分の頂点(位置・法線・UV・ボーンの重み)を作る
	static SkinVertex BuildSkinVertex(FbxMesh* mesh, int polygon, int corner, const FbxAMatrix& meshGlobal,
		const char* uvSetName, const VertexWeights& weights);
	//FBXファイルを開き、新しいシーンに読み込む(失敗したらnullptr)
	FbxScene* ImportScene(const std::string& filePath, const char* sceneName);

	//シーンに入っている全AnimStackをクリップにする(戻り値:クリップの数)
	int SampleAllAnimStacks(FbxScene* scene, const Skeleton& skeleton, std::vector<AnimationClip>& outClips);

	//1つのAnimStackを一定間隔でサンプリングしてクリップにする
	bool SampleAnimStack(FbxScene* scene, FbxAnimStack* animStack, const Skeleton& skeleton, AnimationClip& outClip);

	FbxManager* fbxManager_ = nullptr;	//FBX　SDK全体のメモリ、オブジェクト工場
	FbxIOSettings* ioSetting_ = nullptr;	//読み込み時の設定
	FbxScene* fbxScene_ = nullptr;	//現在開いている１体分のFBXシーンデータ全体
	int sceneId_ = 0;	//fbxScene_を入れ替えるたびに増やす番号(遅延読み込みのクリップが、どのシーンのものか確かめるため)
	std::unordered_map<FbxNode*, int> nodeToBone_;	//ノード→ボーン番号(LoadSkeletonで作り、メッシュの読み込みで使う)
};
