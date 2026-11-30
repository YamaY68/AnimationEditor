#include "FbxAnimationExporter.h"
#include<fbxsdk.h>
#include<algorithm>
#include<cmath>
#include<DirectXMath.h>
#include"../Common/EditorConstants.h"

using namespace DirectX;

namespace
{
	//FBXの1ボーン分のアニメーションカーブ(移動・回転・スケールのXYZ)
	struct BoneCurves
	{
		FbxNode* node = nullptr;
		FbxAnimCurve* translation[3] = {};
		FbxAnimCurve* rotation[3] = {};
		FbxAnimCurve* scaling[3] = {};
	};

	//Shift-JIS(ファイルダイアログが返すパス)を、UTF-8(FBX SDKに渡すパス)に変換する
	std::string AnsiToUtf8(const std::string& ansi)
	{
		char* utf8 = nullptr;
		FbxAnsiToUTF8(ansi.c_str(), utf8);
		std::string result = utf8 ? utf8 : "";
		FbxFree(utf8);
		return result;
	}

	/// <summary>
	/// ボーンの前回転・後回転(元のモデルのボーンに設定されているもの)
	/// FBXでは、ボーンのローカルの回転は「前回転 × Lcl Rotation × 後回転の逆」で決まる
	/// エディタはこれを全部かけた回転で姿勢を持っているので、書き出すときに前回転・後回転のぶんを差し引く
	/// (差し引かないと、ゲーム側でモデルの前回転が足されて、前回転が2回かかってしまう)
	/// </summary>
	struct BoneRotationFrame
	{
		XMFLOAT4 preRotation = { 0.0f, 0.0f, 0.0f, 1.0f };	//前回転(クォータニオン)
		XMFLOAT4 postRotation = { 0.0f, 0.0f, 0.0f, 1.0f };	//後回転(クォータニオン)
	};

	//XYZ順のオイラー角(度。FBXの前回転・後回転の形)を、クォータニオンにする
	XMFLOAT4 EulerToQuaternion(const FbxVector4& euler)
	{
		FbxAMatrix m;
		m.SetR(euler);
		const FbxQuaternion q = m.GetQ();
		return { static_cast<float>(q[0]), static_cast<float>(q[1]), static_cast<float>(q[2]), static_cast<float>(q[3]) };
	}

	/// <summary>
	/// Transform(移動・回転・スケール)を、FBXのLcl Translation / Rotation / Scaling の値にする
	/// 回転は、前回転・後回転のぶんを差し引いてから、XYZ順のオイラー角(度)にする
	/// </summary>
	void ToFbxTRS(const Transform& trs, const BoneRotationFrame& frame, FbxVector4& outT, FbxVector4& outR, FbxVector4& outS)
	{
		//FBXの「前回転 × R × 後回転の逆」を、DirectXMathの掛け算の順(左から順にかかる)で書くと
		//「後回転の逆 → R → 前回転」なので、R は「後回転 → 今の回転 → 前回転の逆」で求まる
		const XMVECTOR pre = XMLoadFloat4(&frame.preRotation);
		const XMVECTOR post = XMLoadFloat4(&frame.postRotation);
		const XMVECTOR rotation = XMLoadFloat4(&trs.rotation_);
		XMFLOAT4 lclRotation;
		XMStoreFloat4(&lclRotation, XMQuaternionNormalize(
			XMQuaternionMultiply(XMQuaternionMultiply(post, rotation), XMQuaternionInverse(pre))));

		FbxAMatrix m;
		m.SetTQS(
			FbxVector4(trs.translation_.x, trs.translation_.y, trs.translation_.z),
			FbxQuaternion(lclRotation.x, lclRotation.y, lclRotation.z, lclRotation.w),
			FbxVector4(trs.scale_.x, trs.scale_.y, trs.scale_.z));
		outT = m.GetT();
		outR = m.GetR();
		outS = m.GetS();
	}

	/// <summary>
	/// 元のモデルのボーンから、前回転・後回転と、スケールの引き継ぎ方を写す
	/// (ゲーム側でモデルとアニメーションを組み合わせたときに、同じ計算になるように)
	/// </summary>
	/// <returns>写した前回転・後回転(元のボーンが無い・前回転が無効なら、回転なし)</returns>
	BoneRotationFrame CopyRotationFrame(FbxNode* source, FbxNode* target)
	{
		BoneRotationFrame frame;
		if (source == nullptr) return frame;

		target->SetTransformationInheritType(source->InheritType.Get());

		//前回転・後回転は、RotationActiveが有効なときだけ使われる
		if (!source->GetRotationActive()) return frame;
		const FbxVector4 pre = source->GetPreRotation(FbxNode::eSourcePivot);
		const FbxVector4 post = source->GetPostRotation(FbxNode::eSourcePivot);
		target->SetRotationActive(true);
		target->SetPreRotation(FbxNode::eSourcePivot, pre);
		target->SetPostRotation(FbxNode::eSourcePivot, post);

		frame.preRotation = EulerToQuaternion(pre);
		frame.postRotation = EulerToQuaternion(post);
		return frame;
	}

	/// <summary>
	/// スケルトンと同じ名前・親子関係で、ボーンだけのノードをシーンに作る
	/// (メッシュ・スキン・マテリアルは作らない。アニメーションだけのFBXにするため)
	/// </summary>
	/// <param name="sourceScene">元のモデルのシーン(前回転・後回転を写すため)</param>
	/// <param name="outFrames">ボーン番号ごとの前回転・後回転</param>
	/// <returns>ボーン番号ごとのノード</returns>
	std::vector<FbxNode*> CreateBoneNodes(FbxScene* scene, const Skeleton& skeleton, FbxScene* sourceScene,
		std::vector<BoneRotationFrame>& outFrames)
	{
		std::vector<FbxNode*> nodes(skeleton.GetBoneCount(), nullptr);
		outFrames.assign(skeleton.GetBoneCount(), BoneRotationFrame{});
		for (size_t b = 0; b < skeleton.GetBoneCount(); ++b)
		{
			const Bone& bone = skeleton.GetBone(b);
			FbxNode* node = FbxNode::Create(scene, bone.name_.c_str());

			//ボーンとして扱われるよう、スケルトンの属性を付ける(一番上だけRoot、ほかはLimbNode)
			FbxSkeleton* attribute = FbxSkeleton::Create(scene, bone.name_.c_str());
			attribute->SetSkeletonType(bone.parentIndex_ < 0 ? FbxSkeleton::eRoot : FbxSkeleton::eLimbNode);
			node->SetNodeAttribute(attribute);

			//元のモデルの同じ名前のボーンから、前回転・後回転を写す
			outFrames[b] = CopyRotationFrame(sourceScene->FindNodeByName(bone.name_.c_str()), node);

			//アニメーションが無いときの姿勢は、バインドポーズにする(前回転・後回転のぶんは差し引く)
			FbxVector4 t, r, sc;
			ToFbxTRS(bone.bindPoseLocal_, outFrames[b], t, r, sc);
			node->LclTranslation.Set(FbxDouble3(t[0], t[1], t[2]));
			node->LclRotation.Set(FbxDouble3(r[0], r[1], r[2]));
			node->LclScaling.Set(FbxDouble3(sc[0], sc[1], sc[2]));

			//親の下につなぐ(ボーンは親が先に並んでいるので、親のノードはもう作ってある)
			const int parent = bone.parentIndex_;
			FbxNode* parentNode = (parent >= 0 && parent < static_cast<int>(b)) ? nodes[parent] : scene->GetRootNode();
			parentNode->AddChild(node);
			nodes[b] = node;
		}
		return nodes;
	}

	//AnimStackの名前に使えない文字を置き換える
	std::string ToStackName(const std::string& clipName)
	{
		std::string name = clipName.empty() ? "Take" : clipName;
		std::replace(name.begin(), name.end(), '/', '_');
		return name;
	}

	//キーを1つ打つ(線形補間)
	void AddKey(FbxAnimCurve* curve, const FbxTime& time, double value)
	{
		const int index = curve->KeyAdd(time);
		curve->KeySet(index, time, static_cast<float>(value), FbxAnimCurveDef::eInterpolationLinear);
	}

	/// <summary>
	/// クリップ1本を、一定間隔で全ボーンのキーにしてAnimStackを作る
	/// </summary>
	void BakeClip(FbxScene* scene, const Skeleton& skeleton, const std::vector<FbxNode*>& boneNodes,
		const std::vector<BoneRotationFrame>& frames, const AnimationClip& clip)
	{
		const std::string stackName = ToStackName(clip.name_);
		FbxAnimStack* stack = FbxAnimStack::Create(scene, stackName.c_str());
		FbxAnimLayer* layer = FbxAnimLayer::Create(scene, "Base Layer");
		stack->AddMember(layer);

		//ボーンごとにカーブを作る
		std::vector<BoneCurves> curves;
		curves.reserve(boneNodes.size());
		for (FbxNode* node : boneNodes)
		{
			BoneCurves c;
			c.node = node;
			if (node)
			{
				const char* axes[3] = { FBXSDK_CURVENODE_COMPONENT_X, FBXSDK_CURVENODE_COMPONENT_Y, FBXSDK_CURVENODE_COMPONENT_Z };
				for (int a = 0; a < 3; ++a)
				{
					c.translation[a] = node->LclTranslation.GetCurve(layer, axes[a], true);
					c.rotation[a] = node->LclRotation.GetCurve(layer, axes[a], true);
					c.scaling[a] = node->LclScaling.GetCurve(layer, axes[a], true);
					c.translation[a]->KeyModifyBegin();
					c.rotation[a]->KeyModifyBegin();
					c.scaling[a]->KeyModifyBegin();
				}
			}
			curves.push_back(c);
		}

		//一定間隔で姿勢を求めてキーを打つ(最後は端数があっても終端ちょうどにする。読み込みと同じ)
		const float duration = clip.duration_;
		const int frameCount = static_cast<int>(duration * EditorConst::kSampleFrameRate);
		Pose pose;
		for (int f = 0; f <= frameCount; ++f)
		{
			const float t = (f == frameCount) ? duration : (f * EditorConst::kFrameDuration);
			FbxTime time;
			time.SetSecondDouble(t);

			//キーの無いボーンはバインドポーズのまま
			pose = skeleton.CreateBindPose();
			clip.Sample(t, skeleton, pose);

			for (size_t b = 0; b < curves.size(); ++b)
			{
				const BoneCurves& c = curves[b];
				if (!c.node) continue;

				FbxVector4 tr, rot, sc;
				ToFbxTRS(pose[b], frames[b], tr, rot, sc);
				for (int a = 0; a < 3; ++a)
				{
					AddKey(c.translation[a], time, tr[a]);
					AddKey(c.rotation[a], time, rot[a]);
					AddKey(c.scaling[a], time, sc[a]);
				}
			}
		}

		for (BoneCurves& c : curves)
		{
			if (!c.node) continue;
			for (int a = 0; a < 3; ++a)
			{
				c.translation[a]->KeyModifyEnd();
				c.rotation[a]->KeyModifyEnd();
				c.scaling[a]->KeyModifyEnd();
			}
			//オイラー角が±180度をまたいで飛ばないようにつなげる
			//(飛んだままだと、キーとキーの間で逆向きにぐるっと回ってしまう)
			FbxAnimCurveFilterUnroll unroll;
			unroll.Apply(c.rotation, 3);
		}

		//AnimStackの長さ
		FbxTime start;
		FbxTime stop;
		start.SetSecondDouble(0.0);
		stop.SetSecondDouble(duration);
		stack->LocalStart = start;
		stack->LocalStop = stop;
		stack->ReferenceStart = start;
		stack->ReferenceStop = stop;

		//読み込む側のツールが長さを見つけられるよう、TakeInfoにも書いておく
		FbxTakeInfo takeInfo;
		takeInfo.mName = stackName.c_str();
		takeInfo.mLocalTimeSpan.Set(start, stop);
		takeInfo.mReferenceTimeSpan.Set(start, stop);
		scene->SetTakeInfo(takeInfo);
	}
}

bool FbxAnimationExporter::Export(const std::string& modelPath, const std::string& outputPath,
	const Skeleton& skeleton, const std::vector<const AnimationClip*>& clips, std::string& outError)
{
	if (clips.empty())
	{
		outError = "書き出すクリップがありません";
		return false;
	}
	if (skeleton.GetBoneCount() == 0)
	{
		outError = "ボーンがありません";
		return false;
	}

	FbxManager* manager = FbxManager::Create();
	if (!manager)
	{
		outError = "FBX SDKを初期化できませんでした";
		return false;
	}
	FbxIOSettings* ioSettings = FbxIOSettings::Create(manager, IOSROOT);
	manager->SetIOSettings(ioSettings);

	bool succeeded = false;
	FbxScene* sourceScene = nullptr;
	FbxScene* scene = nullptr;
	do
	{
		//---------- モデルの元のFBXから、座標系と単位を取り出す ----------
		//(ボーンの値は元のFBXの単位(cm・mなど)のままなので、合わせないと大きさや向きが変わる)
		FbxImporter* importer = FbxImporter::Create(manager, "");
		if (!importer->Initialize(AnsiToUtf8(modelPath).c_str(), -1, ioSettings))	//日本語を含むパスでも開けるように
		{
			importer->Destroy();
			outError = "モデルのFBXを開けませんでした: " + modelPath;
			break;
		}
		sourceScene = FbxScene::Create(manager, "SourceScene");
		const bool imported = importer->Import(sourceScene);
		importer->Destroy();
		if (!imported)
		{
			outError = "モデルのFBXを読み込めませんでした: " + modelPath;
			break;
		}

		//---------- ボーンだけの新しいシーンを作る ----------
		scene = FbxScene::Create(manager, "ExportScene");
		FbxGlobalSettings& settings = scene->GetGlobalSettings();
		settings.SetAxisSystem(sourceScene->GetGlobalSettings().GetAxisSystem());
		settings.SetSystemUnit(sourceScene->GetGlobalSettings().GetSystemUnit());
		settings.SetTimeMode(FbxTime::ConvertFrameRateToTimeMode(EditorConst::kSampleFrameRate));

		//ボーンを作る(元のモデルのボーンの前回転・後回転も写す)
		std::vector<BoneRotationFrame> frames;
		const std::vector<FbxNode*> boneNodes = CreateBoneNodes(scene, skeleton, sourceScene, frames);

		//---------- クリップをAnimStackにする ----------
		for (const AnimationClip* clip : clips)
		{
			if (clip) BakeClip(scene, skeleton, boneNodes, frames, *clip);
		}
		//最初のクリップを、開いたときに選ばれているAnimStackにする
		if (FbxAnimStack* first = scene->GetSrcObject<FbxAnimStack>(0))
		{
			scene->SetCurrentAnimationStack(first);
			settings.SetTimelineDefaultTimeSpan(first->GetLocalTimeSpan());
		}

		//---------- 書き出す ----------
		ioSettings->SetBoolProp(EXP_FBX_ANIMATION, true);

		FbxExporter* exporter = FbxExporter::Create(manager, "");
		const int format = manager->GetIOPluginRegistry()->GetNativeWriterFormat();	//バイナリのFBX
		if (!exporter->Initialize(AnsiToUtf8(outputPath).c_str(), format, ioSettings))
		{
			outError = std::string("保存先を開けませんでした: ") + exporter->GetStatus().GetErrorString();
			exporter->Destroy();
			break;
		}
		succeeded = exporter->Export(scene);
		if (!succeeded)
		{
			outError = std::string("書き出しに失敗しました: ") + exporter->GetStatus().GetErrorString();
		}
		exporter->Destroy();
	} while (false);

	if (scene) scene->Destroy();
	if (sourceScene) sourceScene->Destroy();
	manager->Destroy();	//IOSettingsもここで一緒に消える
	return succeeded;
}