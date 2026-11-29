#include "FbxModelLoader.h"
#include <filesystem>
#include <iostream>
#include <algorithm>
#include <functional>
#include <unordered_map>
#include <system_error>
#include <DxLib.h>
#include "../Common/EditorConstants.h"
using namespace DirectX;

// FbxAMatrix を DirectX::XMFLOAT4X4 へ変換
static XMFLOAT4X4 ToXMFLOAT4X4(const FbxAMatrix& src)
{
	XMFLOAT4X4 dst;
	for (int r = 0; r < 4; ++r)
	{
		for (int c = 0; c < 4; ++c)
		{
			dst.m[r][c] = static_cast<float>(src.Get(r, c));
		}
	}
	return dst;
}

// UTF-8の文字列(FBX SDKが返すもの)を、Shift-JIS(DxLibに渡すもの)に変換する
static std::string Utf8ToAnsi(const char* utf8)
{
	char* ansi = nullptr;
	FbxUTF8ToAnsi(utf8, ansi);	// FBX SDK付属の変換関数(変換後の文字列はFbxFreeで解放する)
	std::string result = ansi ? ansi : "";
	FbxFree(ansi);
	return result;
}

// Shift-JISの文字列(ファイルダイアログやドラッグ＆ドロップで受け取るパス)を、UTF-8(FBX SDKに渡すもの)に変換する
// (変換しないと、ユーザー名やフォルダ名に日本語が入ったパスのFBXを開けない)
static std::string AnsiToUtf8(const std::string& ansi)
{
	char* utf8 = nullptr;
	FbxAnsiToUTF8(ansi.c_str(), utf8);	// FBX SDK付属の変換関数(変換後の文字列はFbxFreeで解放する)
	std::string result = utf8 ? utf8 : "";
	FbxFree(utf8);
	return result;
}


// FBX SDK が .fbm へ展開したテクスチャをロードしてハンドルを返す
static int LoadFbxNodeTexture(FbxNode* node, std::unordered_map<FbxVideo*, int>& cache)
{
	if (!node) return -1;

	int matCount = node->GetMaterialCount();
	for (int m = 0; m < matCount; ++m)
	{
		FbxSurfaceMaterial* mat = node->GetMaterial(m);
		if (!mat) continue;

		FbxProperty prop = mat->FindProperty(FbxSurfaceMaterial::sDiffuse);
		if (!prop.IsValid()) continue;

		FbxFileTexture* fileTex = nullptr;
		if (prop.GetSrcObjectCount<FbxLayeredTexture>() > 0)
		{
			FbxLayeredTexture* layered = prop.GetSrcObject<FbxLayeredTexture>(0);
			if (layered && layered->GetSrcObjectCount<FbxFileTexture>() > 0)
			{
				fileTex = layered->GetSrcObject<FbxFileTexture>(0);
			}
		}
		else if (prop.GetSrcObjectCount<FbxFileTexture>() > 0)
		{
			fileTex = prop.GetSrcObject<FbxFileTexture>(0);
		}

		if (!fileTex) continue;

		FbxVideo* video = fileTex->GetSrcObject<FbxVideo>(0);
		if (!video) continue;

		// 既にロード済みならキャッシュを返す
		auto it = cache.find(video);
		if (it != cache.end())
		{
			return it->second;
		}

		//FbxStringを一時変数に受けてから文字列を取り出す(一時オブジェクトのまま使うと、文の終わりで消えるため)
		FbxString fileNameStr = video->GetFileName();
		const char* utf8Path = fileNameStr.Buffer();
		if (utf8Path == nullptr || utf8Path[0] == '\0') continue;

		try
		{
			//FBX SDKのパスはUTF-8なので、char8_tとして渡してUTF-8だと伝える
			//(std::stringのまま渡すと、Shift-JISとして変換されて、日本語などが入っていると例外になる)
			std::error_code ec;
			const std::filesystem::path texPath(reinterpret_cast<const char8_t*>(utf8Path));
			if (!std::filesystem::exists(texPath, ec)) continue;
		}
		catch (const std::exception&)
		{
			//それでも変換できないパス(壊れた文字列など)は、テクスチャなしとして扱う
			continue;
		}

		//DxLibはShift-JISでパスを受け取るので、変換してから渡す
		int handle = LoadGraph(Utf8ToAnsi(utf8Path).c_str());
		if (handle != -1)
		{
			cache[video] = handle;
			return handle;
		}
	}

	return -1;
}


// FbxAMatrix(ローカル行列)を、移動・回転・スケールに分けてTransformにする
static Transform ToTransform(const FbxAMatrix& m)
{
	FbxVector4 t = m.GetT();
	FbxQuaternion q = m.GetQ();
	FbxVector4 s = m.GetS();
	return Transform(
		XMFLOAT3(static_cast<float>(t[0]), static_cast<float>(t[1]), static_cast<float>(t[2])),
		XMFLOAT4(static_cast<float>(q[0]), static_cast<float>(q[1]), static_cast<float>(q[2]), static_cast<float>(q[3])),
		XMFLOAT3(static_cast<float>(s[0]), static_cast<float>(s[1]), static_cast<float>(s[2])));
}

// ノードの「ジオメトリ変換」を行列にする
// 3ds Maxなどで書き出したFBXでは、メッシュの頂点がノードの位置からさらにずれていることがあり、そのずれを表す
// (このずれは子ノードには伝わらず、そのノードのメッシュにだけかかる)
static FbxAMatrix GetGeometryTransform(FbxNode* node)
{
	return FbxAMatrix(
		node->GetGeometricTranslation(FbxNode::eSourcePivot),
		node->GetGeometricRotation(FbxNode::eSourcePivot),
		node->GetGeometricScaling(FbxNode::eSourcePivot));
}

// AnimStackの開始時刻と長さ(秒)を求める
// FBXによって長さの書き込み場所が違うので、AnimStack → TakeInfo → シーン全体のタイムライン の順に探す
static void GetAnimStackTimeSpan(FbxScene* scene, FbxAnimStack* animStack, FbxTime& outStart, float& outDuration)
{
	//これより短い長さは「記録されていない」とみなす
	constexpr float kMinValidDuration = 0.05f;

	FbxTimeSpan timeSpan = animStack->GetLocalTimeSpan();
	outStart = timeSpan.GetStart();
	outDuration = static_cast<float>(timeSpan.GetDuration().GetSecondDouble());
	if (outDuration > kMinValidDuration) return;

	if (FbxTakeInfo* takeInfo = scene->GetTakeInfo(animStack->GetName()))
	{
		outStart = takeInfo->mLocalTimeSpan.GetStart();
		outDuration = static_cast<float>(takeInfo->mLocalTimeSpan.GetDuration().GetSecondDouble());
		if (outDuration > kMinValidDuration) return;
	}

	scene->GetGlobalSettings().GetTimelineDefaultTimeSpan(timeSpan);
	outStart = timeSpan.GetStart();
	outDuration = static_cast<float>(timeSpan.GetDuration().GetSecondDouble());
}

// シーンの中から、メッシュを持つノードをすべて集める
static std::vector<FbxNode*> CollectMeshNodes(FbxScene* scene)
{
	std::vector<FbxNode*> meshNodes;
	std::function<void(FbxNode*)> visit = [&](FbxNode* node)
		{
			if (!node) return;
			if (node->GetMesh()) meshNodes.push_back(node);
			for (int i = 0; i < node->GetChildCount(); ++i) visit(node->GetChild(i));
		};
	visit(scene->GetRootNode());
	return meshNodes;
}

// メッシュのバインド時(スキンを付けたとき)のワールド行列
// スキンがあれば、スキンを付けたときに記録された行列(クラスタのTransformMatrix)を使う
// 無ければ、アニメーションを含まない初期状態の行列を使う
// (フレーム0の行列を使うと、モデルにアニメーションが入っているときに、その姿勢で頂点が固定されてしまう)
static FbxAMatrix GetMeshBindMatrix(FbxNode* node, FbxMesh* mesh)
{
	FbxAMatrix meshGlobal = node->EvaluateGlobalTransform(FBXSDK_TIME_INFINITE);
	if (mesh->GetDeformerCount(FbxDeformer::eSkin) > 0)
	{
		FbxSkin* firstSkin = static_cast<FbxSkin*>(mesh->GetDeformer(0, FbxDeformer::eSkin));
		if (firstSkin && firstSkin->GetClusterCount() > 0)
		{
			firstSkin->GetCluster(0)->GetTransformMatrix(meshGlobal);
		}
	}
	//ジオメトリ変換(メッシュだけにかかるずれ)も含める
	return meshGlobal * GetGeometryTransform(node);
}

// バインド時のボーンのワールド行列(クラスタのTransformLinkMatrix)の逆行列を、逆バインド行列としてボーンに保存する
static void StoreInverseBindMatrix(FbxCluster* cluster, Skeleton& skeleton, int boneIndex)
{
	FbxAMatrix transformLinkMatrix;
	cluster->GetTransformLinkMatrix(transformLinkMatrix);

	const XMFLOAT4X4 bindMatrix = ToXMFLOAT4X4(transformLinkMatrix);
	XMVECTOR det;
	const XMMATRIX inverseBind = XMMatrixInverse(&det, XMLoadFloat4x4(&bindMatrix));
	XMStoreFloat4x4(&skeleton.GetBone(boneIndex).invBindMatrix_, inverseBind);
}

FbxModelLoader::FbxModelLoader(void)
{
}

FbxModelLoader::~FbxModelLoader(void)
{
	Finalize();
}

bool FbxModelLoader::Initialize(void)
{
	if (!fbxManager_)
	{
		fbxManager_ = FbxManager::Create();
		if (!fbxManager_) return false;

		ioSetting_ = FbxIOSettings::Create(fbxManager_, IOSROOT);
		ioSetting_->SetBoolProp(IMP_FBX_EXTRACT_EMBEDDED_DATA, true);
		fbxManager_->SetIOSettings(ioSetting_);
	}
	return true;
}

void FbxModelLoader::Finalize(void)
{
	if (fbxScene_)
	{
		fbxScene_->Destroy();
		fbxScene_ = nullptr;
	}
	if (ioSetting_)
	{
		ioSetting_->Destroy();
		ioSetting_ = nullptr;
	}
	if (fbxManager_)
	{
		fbxManager_->Destroy();
		fbxManager_ = nullptr;
	}
}

FbxScene* FbxModelLoader::ImportScene(const std::string& filePath, const char* sceneName)
{
	if (!Initialize()) return nullptr;

	fbxsdk::FbxImporter* importer = fbxsdk::FbxImporter::Create(fbxManager_, "");
	//FBX SDKはパスをUTF-8で受け取るので変換する(日本語を含むパスでも開けるように)
	if (!importer->Initialize(AnsiToUtf8(filePath).c_str(), -1, ioSetting_)) {
		importer->Destroy();
		return nullptr;
	}

	FbxScene* scene = FbxScene::Create(fbxManager_, sceneName);
	const bool imported = importer->Import(scene);
	importer->Destroy();

	if (!imported)
	{
		scene->Destroy();
		return nullptr;
	}
	return scene;
}

/// FBXファイルからボーン階層を構築する
bool FbxModelLoader::LoadSkeleton(const std::string& filePath, Skeleton& outSkeleton)
{
	FbxScene* scene = ImportScene(filePath, "ImportScene");
	if (!scene) return false;

	if (fbxScene_) fbxScene_->Destroy();
	fbxScene_ = scene;
	++sceneId_;	//シーンが替わったので、前のシーンの遅延読み込みクリップは使えなくなる

	//ボーンとして扱うノードを先に集めてから、ルートノードから深さ優先探索でボーン階層を構築
	nodeToBone_.clear();
	const std::unordered_set<FbxNode*> boneNodes = CollectBoneNodes(fbxScene_);
	FbxNode* rootNode = fbxScene_->GetRootNode();
	if (rootNode)
	{
		for (int i = 0; i < rootNode->GetChildCount(); ++i)
		{
			ProcessSkeletonHierarchy(rootNode->GetChild(i), -1, boneNodes, outSkeleton);
		}
	}
	return outSkeleton.GetBoneCount() > 0;
}

bool FbxModelLoader::LoadMeshWithSkinning(Skeleton& skeleton, FbxMeshModel& outMeshModel)
{
	if (!fbxScene_) return false;

	//シーン内の全ポリゴンを三角形に分割する(頂点を3つずつ展開するため)
	FbxGeometryConverter geomConverter(fbxManager_);
	geomConverter.Triangulate(fbxScene_, true);

	const std::vector<FbxNode*> meshNodes = CollectMeshNodes(fbxScene_);
	if (meshNodes.empty()) return false;

	outMeshModel.ReleaseTextures();
	outMeshModel.sourceVertices_.clear();
	outMeshModel.subMeshes_.clear();

	//同じ埋め込みテクスチャを複数のパーツで使い回すためのキャッシュ
	std::unordered_map<FbxVideo*, int> textureCache;
	for (FbxNode* node : meshNodes)
	{
		AppendMesh(node, skeleton, outMeshModel, textureCache);
	}
	return !outMeshModel.sourceVertices_.empty();
}

void FbxModelLoader::AppendMesh(FbxNode* node, Skeleton& skeleton, FbxMeshModel& outMeshModel,
	std::unordered_map<FbxVideo*, int>& textureCache)
{
	FbxMesh* mesh = node->GetMesh();
	if (!mesh) return;

	//コントロールポイント(頂点の元)ごとに、影響を受けるボーンと重みを集める
	//スキンが無いメッシュ(ボーンにくっついているだけの硬いパーツ)は、一番近い親ボーンに割り当てる
	std::vector<VertexWeights> weights(mesh->GetControlPointsCount());
	if (CollectSkinWeights(mesh, skeleton, weights) == 0)
	{
		AssignRigidWeights(node, weights);
	}

	//UVセットの名前(UVが無ければnullptr)
	const char* uvSetName = (mesh->GetElementUVCount() > 0) ? mesh->GetElementUV(0)->GetName() : nullptr;

	//このメッシュを1つのサブメッシュ(テクスチャ1枚分の描画単位)として記録する
	SubMesh subMesh;
	subMesh.startIndex_ = static_cast<int>(outMeshModel.sourceVertices_.size());
	subMesh.textureHandle_ = LoadFbxNodeTexture(node, textureCache);

	//ポリゴンごとに頂点を展開する
	//DxLib(左手系)に合わせて、時計回り(0, 2, 1)の順に並べる
	const FbxAMatrix meshGlobal = GetMeshBindMatrix(node, mesh);
	const int polygonCount = mesh->GetPolygonCount();
	constexpr int kWinding[3] = { 0, 2, 1 };
	for (int p = 0; p < polygonCount; ++p)
	{
		for (int corner : kWinding)
		{
			const int cpIndex = mesh->GetPolygonVertex(p, corner);
			outMeshModel.sourceVertices_.push_back(
				BuildSkinVertex(mesh, p, corner, meshGlobal, uvSetName, weights[cpIndex]));
		}
	}

	subMesh.indexCount_ = polygonCount * 3;
	outMeshModel.subMeshes_.push_back(subMesh);
}

int FbxModelLoader::CollectSkinWeights(FbxMesh* mesh, Skeleton& skeleton, std::vector<VertexWeights>& outWeights) const
{
	const int cpCount = static_cast<int>(outWeights.size());
	const int skinCount = mesh->GetDeformerCount(FbxDeformer::eSkin);
	for (int s = 0; s < skinCount; ++s)
	{
		FbxSkin* skin = static_cast<FbxSkin*>(mesh->GetDeformer(s, FbxDeformer::eSkin));
		for (int c = 0; c < skin->GetClusterCount(); ++c)
		{
			//クラスタ1つ = 1本のボーンが、どのコントロールポイントにどれだけ影響するか
			FbxCluster* cluster = skin->GetCluster(c);
			FbxNode* linkNode = cluster->GetLink();
			if (!linkNode) continue;

			//名前ではなくノードそのもので探す(同じ名前のノードがあっても取り違えないように)
			auto boneIt = nodeToBone_.find(linkNode);
			if (boneIt == nodeToBone_.end()) continue;
			const int boneIndex = boneIt->second;

			StoreInverseBindMatrix(cluster, skeleton, boneIndex);

			//このボーンが影響を与えるコントロールポイントと、その重み
			const int indexCount = cluster->GetControlPointIndicesCount();
			const int* cpIndices = cluster->GetControlPointIndices();
			const double* clusterWeights = cluster->GetControlPointWeights();
			for (int k = 0; k < indexCount; ++k)
			{
				const int cpIndex = cpIndices[k];
				if (cpIndex < 0 || cpIndex >= cpCount) continue;
				AddBoneWeight(outWeights[cpIndex], boneIndex, static_cast<float>(clusterWeights[k]));
			}
		}
	}
	return skinCount;
}

void FbxModelLoader::AssignRigidWeights(FbxNode* node, std::vector<VertexWeights>& inOutWeights) const
{
	//一番近い親ボーンに、全頂点を重み1で割り当てて、そのボーンと一緒に動くようにする
	const int rigidBone = FindNearestBone(node);
	if (rigidBone < 0) return;

	for (VertexWeights& info : inOutWeights)
	{
		info.indices[0] = rigidBone;
		info.weights[0] = 1.0f;
	}
}

void FbxModelLoader::AddBoneWeight(VertexWeights& inOutWeights, int boneIndex, float weight)
{
	//重みが大きい順に、上位4本までを残す(挿入ソート)
	for (int slot = 0; slot < kMaxBoneInfluences; ++slot)
	{
		if (weight <= inOutWeights.weights[slot]) continue;

		//入れる場所より後ろを1つずつずらし、空いた場所に入れる
		for (int shift = kMaxBoneInfluences - 1; shift > slot; --shift)
		{
			inOutWeights.weights[shift] = inOutWeights.weights[shift - 1];
			inOutWeights.indices[shift] = inOutWeights.indices[shift - 1];
		}
		inOutWeights.weights[slot] = weight;
		inOutWeights.indices[slot] = boneIndex;
		return;
	}
}

SkinVertex FbxModelLoader::BuildSkinVertex(FbxMesh* mesh, int polygon, int corner, const FbxAMatrix& meshGlobal,
	const char* uvSetName, const VertexWeights& weights)
{
	SkinVertex vert;

	//位置(メッシュのバインド時の位置に置く)
	const int cpIndex = mesh->GetPolygonVertex(polygon, corner);
	const FbxVector4 pos = meshGlobal.MultT(mesh->GetControlPoints()[cpIndex]);
	vert.position_ = { static_cast<float>(pos[0]), static_cast<float>(pos[1]), static_cast<float>(pos[2]) };

	//法線(頂点と同じ向きに回す。位置の移動は関係ないので回転だけ)
	FbxVector4 norm;
	if (mesh->GetPolygonVertexNormal(polygon, corner, norm))
	{
		norm = meshGlobal.MultR(norm);
		vert.normal_ = { static_cast<float>(norm[0]), static_cast<float>(norm[1]), static_cast<float>(norm[2]) };
	}

	//UV(DxLibはVが上下逆なので反転する)
	if (uvSetName)
	{
		FbxVector2 uv;
		bool unmapped;
		if (mesh->GetPolygonVertexUV(polygon, corner, uvSetName, uv, unmapped))
		{
			vert.uv_ = { static_cast<float>(uv[0]), 1.0f - static_cast<float>(uv[1]) };
		}
	}

	//ボーンの重み(合計が必ず1になるように正規化する)
	float totalWeight = 0.0f;
	for (int k = 0; k < kMaxBoneInfluences; ++k)
	{
		vert.boneWeights_[k] = weights.weights[k];
		vert.boneIndices_[k] = weights.indices[k];
		totalWeight += weights.weights[k];
	}
	if (totalWeight > kMinTotalWeight)
	{
		for (int k = 0; k < kMaxBoneInfluences; ++k) vert.boneWeights_[k] /= totalWeight;
	}
	return vert;
}

int FbxModelLoader::LoadAnimations(const std::string& filePath, const Skeleton& skeleton, std::vector<AnimationClip>& outClips)
{
	//アニメーション読み込み用の一時シーン(モデルのシーンとは別に開く)
	FbxScene* scene = ImportScene(filePath, "AnimScene");
	if (!scene) return 0;

	const int count = SampleAllAnimStacks(scene, skeleton, outClips);
	scene->Destroy();
	return count;
}

int FbxModelLoader::ListEmbeddedAnimations(std::vector<AnimationClip>& outClips)
{
	if (!fbxScene_) return 0;

	int count = 0;
	const int animStackCount = fbxScene_->GetSrcObjectCount<FbxAnimStack>();
	for (int i = 0; i < animStackCount; ++i)
	{
		FbxAnimStack* animStack = fbxScene_->GetSrcObject<FbxAnimStack>(i);

		//長さだけは先に求めておく(タイムラインに表示するため。中身を読むより、ずっと軽い)
		FbxTime startTime;
		float duration = 0.0f;
		GetAnimStackTimeSpan(fbxScene_, animStack, startTime, duration);
		if (duration <= 0.0f) continue;	//長さの無いAnimStackは、アニメーションとして扱わない

		AnimationClip clip;
		clip.name_ = animStack->GetName();
		clip.duration_ = duration;
		clip.isLoaded_ = false;			//中身はまだ読んでいない
		clip.sourceStackIndex_ = i;
		clip.sourceSceneId_ = sceneId_;
		outClips.push_back(std::move(clip));
		++count;
	}
	return count;
}

bool FbxModelLoader::LoadEmbeddedAnimation(const Skeleton& skeleton, AnimationClip& inOutClip)
{
	//読み込み元のシーンが、もう別のモデルに入れ替わっていたら読み込めない
	if (!fbxScene_ || inOutClip.sourceSceneId_ != sceneId_) return false;

	FbxAnimStack* animStack = fbxScene_->GetSrcObject<FbxAnimStack>(inOutClip.sourceStackIndex_);
	return SampleAnimStack(fbxScene_, animStack, skeleton, inOutClip);
}
int FbxModelLoader::SampleAllAnimStacks(FbxScene* scene, const Skeleton& skeleton, std::vector<AnimationClip>& outClips)
{
	int count = 0;
	const int animStackCount = scene->GetSrcObjectCount<FbxAnimStack>();
	for (int i = 0; i < animStackCount; ++i)
	{
		FbxAnimStack* animStack = scene->GetSrcObject<FbxAnimStack>(i);
		AnimationClip clip;
		if (SampleAnimStack(scene, animStack, skeleton, clip))
		{
			clip.name_ = animStack->GetName();
			outClips.push_back(std::move(clip));
			++count;
		}
	}
	return count;
}

bool FbxModelLoader::SampleAnimStack(FbxScene* scene, FbxAnimStack* animStack, const Skeleton& skeleton, AnimationClip& outClip)
{
	if (!animStack) return false;

	//このAnimStackを有効にする(有効にしないと、EvaluateLocalTransformがアニメーションの無い姿勢を返す)
	scene->SetCurrentAnimationStack(animStack);

	FbxTime startTime;
	float duration = 0.0f;
	GetAnimStackTimeSpan(scene, animStack, startTime, duration);
	if (duration <= 0.0f) return false;	//長さの無いAnimStackは、アニメーションとして扱わない

	outClip.duration_ = duration;
	outClip.boneTracks_.clear();
	outClip.boneTracks_.reserve(skeleton.GetBoneCount());

	const double startSec = startTime.GetSecondDouble();
	const int frameCount = static_cast<int>(duration * EditorConst::kSampleFrameRate);

	//スケルトンの全ボーンについて、同じ名前のノードを探してサンプリングする
	for (size_t b = 0; b < skeleton.GetBoneCount(); ++b)
	{
		FbxNode* node = scene->FindNodeByName(skeleton.GetBone(b).name_.c_str());
		if (!node) continue;

		BoneTrack* track = outClip.GetOrCreateTrack(static_cast<int>(b));

		//一定間隔で姿勢を取り出す(最後は端数があっても終端ちょうどにする)
		for (int f = 0; f <= frameCount; ++f)
		{
			const float t = (f == frameCount) ? duration : (f * EditorConst::kFrameDuration);
			FbxTime fbxTime;
			fbxTime.SetSecondDouble(startSec + t);

			//AnimStackを切り替えたあとに古い計算結果が使われないよう、毎回計算させる(最後の引数true)
			const Transform pose = ToTransform(node->EvaluateLocalTransform(fbxTime, FbxNode::eSourcePivot, false, true));

			track->translationTrack_.AddKey(t, pose.translation_);
			track->rotationTrack_.AddKey(t, pose.rotation_);
			track->scaleTrack_.AddKey(t, pose.scale_);
		}
	}

	return !outClip.boneTracks_.empty();
}

std::unordered_set<FbxNode*> FbxModelLoader::CollectBoneNodes(FbxScene* scene) const
{
	std::unordered_set<FbxNode*> boneNodes;
	FbxNode* root = scene->GetRootNode();
	if (!root) return boneNodes;

	//①スケルトン属性のノードと、②スキンが参照しているノードを集める
	//(動物やメカのモデルでは、ボーンの代わりにNullノードやメッシュノードを使っていることがある)
	std::function<void(FbxNode*)> visit = [&](FbxNode* node)
		{
			FbxNodeAttribute* attr = node->GetNodeAttribute();
			if (attr && attr->GetAttributeType() == FbxNodeAttribute::eSkeleton)
			{
				boneNodes.insert(node);
			}
			if (FbxMesh* mesh = node->GetMesh())
			{
				const int skinCount = mesh->GetDeformerCount(FbxDeformer::eSkin);
				for (int s = 0; s < skinCount; ++s)
				{
					FbxSkin* skin = static_cast<FbxSkin*>(mesh->GetDeformer(s, FbxDeformer::eSkin));
					for (int c = 0; c < skin->GetClusterCount(); ++c)
					{
						if (FbxNode* link = skin->GetCluster(c)->GetLink())
						{
							boneNodes.insert(link);
						}
					}
				}
			}
			for (int i = 0; i < node->GetChildCount(); ++i)
			{
				visit(node->GetChild(i));
			}
		};
	for (int i = 0; i < root->GetChildCount(); ++i)
	{
		visit(root->GetChild(i));
	}

	//③ボーンの祖先も含める
	//(ボーンとボーンの間にあるノードや、全体の親("Armature"など)の移動・回転・スケールを飛ばすと、
	//  ボーンのワールド行列がFBXと合わなくなり、メッシュが崩れるため)
	const std::vector<FbxNode*> found(boneNodes.begin(), boneNodes.end());
	for (FbxNode* node : found)
	{
		for (FbxNode* parent = node->GetParent(); parent && parent != root; parent = parent->GetParent())
		{
			boneNodes.insert(parent);
		}
	}
	return boneNodes;
}

void FbxModelLoader::ProcessSkeletonHierarchy(FbxNode* node, int parentIndex,
	const std::unordered_set<FbxNode*>& boneNodes, Skeleton& outSkeleton)
{
	if (!node) return;

	int currentBoneIndex = parentIndex;

	if (boneNodes.count(node) > 0)
	{
		//アニメーションを含まない初期状態のローカル行列を、バインドポーズにする
		//(フレーム0だと、モデルにアニメーションが入っているときに、その最初の姿勢になってしまう)
		Transform localBindPose = ToTransform(node->EvaluateLocalTransform(FBXSDK_TIME_INFINITE));

		//自分のインデックスを取得し、子ノード探索時の親インデックスとして渡す
		currentBoneIndex = outSkeleton.AddBone(node->GetName(), parentIndex, localBindPose);
		nodeToBone_[node] = currentBoneIndex;
	}
	//子ノードの深さ優先探索
	for (int i = 0; i < node->GetChildCount(); ++i)
	{
		ProcessSkeletonHierarchy(node->GetChild(i), currentBoneIndex, boneNodes, outSkeleton);
	}
}

int FbxModelLoader::FindNearestBone(FbxNode* node) const
{
	//自分自身から親へたどって、最初に見つかったボーン
	for (FbxNode* n = node; n; n = n->GetParent())
	{
		auto it = nodeToBone_.find(n);
		if (it != nodeToBone_.end()) return it->second;
	}
	return -1;
}