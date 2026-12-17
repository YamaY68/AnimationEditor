#include "NotifyImporter.h"
#include<algorithm>
#include<cmath>
#include<cstdlib>
#include<fstream>
#include<iterator>
#include"../Edit/EditorState.h"

namespace
{
	//長さがこれ以上違えば、別の長さのクリップとみなして割合から時刻を求める(秒)
	constexpr float kDurationTolerance = 0.001f;

	/// <summary>
	/// JSONを先頭から順に読む小さな読み取り役
	/// (NotifyExporterの形式が読めればよいので、必要な機能だけ持つ)
	/// </summary>
	class JsonCursor
	{
	public:
		explicit JsonCursor(const std::string& text) : text_(text) {}

		//空白を飛ばして、次の文字がcなら読み進めてtrue
		bool Consume(char c)
		{
			SkipSpace();
			if (pos_ < text_.size() && text_[pos_] == c)
			{
				++pos_;
				return true;
			}
			return false;
		}

		//空白を飛ばして、次の文字を見る(読み進めない)。終わりなら'\0'
		char Peek(void)
		{
			SkipSpace();
			return (pos_ < text_.size()) ? text_[pos_] : '\0';
		}

		//"..." を読む(エスケープも戻す)
		bool ReadString(std::string& out)
		{
			if (!Consume('"')) return false;
			out.clear();
			while (pos_ < text_.size())
			{
				const char c = text_[pos_++];
				if (c == '"') return true;
				if (c != '\\')
				{
					out += c;
					continue;
				}
				if (pos_ >= text_.size()) return false;
				const char e = text_[pos_++];
				switch (e)
				{
				case 'n': out += '\n'; break;
				case 'r': out += '\r'; break;
				case 't': out += '\t'; break;
				case 'b': out += '\b'; break;
				case 'f': out += '\f'; break;
				case 'u':
				{
					//\uXXXX (書き出し側は制御文字にしか使わないので、1バイトの文字だけ戻す)
					if (pos_ + 4 > text_.size()) return false;
					const long code = std::strtol(text_.substr(pos_, 4).c_str(), nullptr, 16);
					pos_ += 4;
					out += (code < 0x80) ? static_cast<char>(code) : '?';
					break;
				}
				default: out += e; break;	// \" \\ \/
				}
			}
			return false;	//閉じる"が無い
		}

		//数値を読む
		bool ReadNumber(float& out)
		{
			SkipSpace();
			const char* begin = text_.c_str() + pos_;
			char* end = nullptr;
			const double value = std::strtod(begin, &end);
			if (end == begin) return false;
			pos_ += static_cast<size_t>(end - begin);
			out = static_cast<float>(value);
			return true;
		}

		//{ "key": 値, ... } を読む。値はreadValue(key)で読む(読まないキーはSkipValueで飛ばす)
		template<class ReadValue>
		bool ReadObject(ReadValue readValue)
		{
			if (!Consume('{')) return false;
			if (Consume('}')) return true;
			do
			{
				std::string key;
				if (!ReadString(key) || !Consume(':')) return false;
				if (!readValue(key)) return false;
			} while (Consume(','));
			return Consume('}');
		}

		//[ 値, ... ] を読む。要素はreadElement()で読む
		template<class ReadElement>
		bool ReadArray(ReadElement readElement)
		{
			if (!Consume('[')) return false;
			if (Consume(']')) return true;
			do
			{
				if (!readElement()) return false;
			} while (Consume(','));
			return Consume(']');
		}

		//値を1つ読み飛ばす(知らないキーの値)
		bool SkipValue(void)
		{
			const char c = Peek();
			if (c == '"') { std::string dummy; return ReadString(dummy); }
			if (c == '{') return ReadObject([this](const std::string&) { return SkipValue(); });
			if (c == '[') return ReadArray([this]() { return SkipValue(); });
			if (ConsumeWord("true") || ConsumeWord("false") || ConsumeWord("null")) return true;
			float dummy = 0.0f;
			return ReadNumber(dummy);
		}

		//読み終わったか(後ろに空白しか無いか)
		bool AtEnd(void) { return Peek() == '\0'; }

		//エラーの場所(何文字目か)
		size_t Position(void) const { return pos_; }

	private:
		void SkipSpace(void)
		{
			while (pos_ < text_.size() &&
				(text_[pos_] == ' ' || text_[pos_] == '\t' || text_[pos_] == '\n' || text_[pos_] == '\r'))
			{
				++pos_;
			}
		}

		bool ConsumeWord(const char* word)
		{
			SkipSpace();
			const std::string w = word;
			if (text_.compare(pos_, w.size(), w) != 0) return false;
			pos_ += w.size();
			return true;
		}

		const std::string& text_;
		size_t pos_ = 0;
	};

	//通知1つ分を読む
	bool ReadNotify(JsonCursor& json, NotifyImporter::ClipNotifies& clip)
	{
		AnimNotify notify;
		float startRate = -1.0f;
		float endRate = -1.0f;
		bool hasEnd = false;

		const bool ok = json.ReadObject([&](const std::string& key)
			{
				if (key == "name") return json.ReadString(notify.name);
				if (key == "arg") return json.ReadString(notify.arg);
				if (key == "time" || key == "start") return json.ReadNumber(notify.startTime);
				if (key == "end") { hasEnd = true; return json.ReadNumber(notify.endTime); }
				if (key == "timeRate" || key == "startRate") return json.ReadNumber(startRate);
				if (key == "endRate") return json.ReadNumber(endRate);
				return json.SkipValue();	//"type" など(単発か区間かは、endの有無で決まる)
			});
		if (!ok) return false;

		//単発の通知は、終わりを始まりと同じにする(AnimNotify::IsRange が false になる)
		if (!hasEnd) notify.endTime = notify.startTime;
		if (endRate < 0.0f) endRate = startRate;

		clip.notifies.push_back(notify);
		clip.startRates.push_back(startRate);
		clip.endRates.push_back(endRate);
		return true;
	}

	//クリップ1つ分を読む
	bool ReadClip(JsonCursor& json, std::vector<NotifyImporter::ClipNotifies>& outClips)
	{
		NotifyImporter::ClipNotifies clip;
		const bool ok = json.ReadObject([&](const std::string& key)
			{
				if (key == "name") return json.ReadString(clip.name);
				if (key == "duration") return json.ReadNumber(clip.duration);
				if (key == "notifies") return json.ReadArray([&]() { return ReadNotify(json, clip); });
				return json.SkipValue();
			});
		if (!ok) return false;
		outClips.push_back(std::move(clip));
		return true;
	}

	//読んだ通知を、実際のクリップの長さに合わせて入れる
	std::vector<AnimNotify> FitToClip(const NotifyImporter::ClipNotifies& source, float duration)
	{
		//長さが違うクリップなら、割合から時刻を求める(同じ長さなら秒をそのまま使う)
		const bool useRate = source.duration > 0.0f && std::fabs(source.duration - duration) > kDurationTolerance;

		std::vector<AnimNotify> notifies = source.notifies;
		for (size_t i = 0; i < notifies.size(); ++i)
		{
			AnimNotify& notify = notifies[i];
			if (useRate && source.startRates[i] >= 0.0f)
			{
				notify.startTime = source.startRates[i] * duration;
				notify.endTime = source.endRates[i] * duration;
			}
			//クリップの範囲に収める
			notify.startTime = std::clamp(notify.startTime, 0.0f, duration);
			notify.endTime = std::clamp(notify.endTime, notify.startTime, duration);
		}
		return notifies;
	}

	//名前が同じクリップの番号(無ければ-1)
	int FindClip(const EditorState& state, const std::string& name)
	{
		for (int i = 0; i < static_cast<int>(state.clips.size()); ++i)
		{
			if (state.clips[i].name_ == name) return i;
		}
		return -1;
	}
}

bool NotifyImporter::Parse(const std::string& json, std::vector<ClipNotifies>& outClips, std::string& outError)
{
	outClips.clear();
	JsonCursor cursor(json);

	bool hasClips = false;
	const bool ok = cursor.ReadObject([&](const std::string& key)
		{
			if (key != "clips") return cursor.SkipValue();
			hasClips = true;
			return cursor.ReadArray([&]() { return ReadClip(cursor, outClips); });
		});

	if (!ok || !cursor.AtEnd())
	{
		outError = "JSONの形式が正しくありません(" + std::to_string(cursor.Position()) + "文字目付近)";
		return false;
	}
	if (!hasClips)
	{
		outError = "\"clips\" がありません";
		return false;
	}
	return true;
}

bool NotifyImporter::Import(const std::string& filePath, EditorState& state,
	int& outAppliedClips, std::vector<std::string>& outSkippedNames, std::string& outError)
{
	outAppliedClips = 0;
	outSkippedNames.clear();

	if (state.clips.empty())
	{
		outError = "読み込み先のクリップがありません(先にモデルを読み込んでください)";
		return false;
	}

	//ファイルを丸ごと読む
	std::ifstream file(filePath, std::ios::binary);
	if (!file)
	{
		outError = "ファイルを開けませんでした\n" + filePath;
		return false;
	}
	std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

	//メモ帳などで保存したときに先頭に付くBOM(EF BB BF)は飛ばす
	if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
	{
		text.erase(0, 3);
	}

	std::vector<ClipNotifies> clips;
	if (!Parse(text, clips, outError)) return false;

	for (const ClipNotifies& source : clips)
	{
		int clipIndex = FindClip(state, source.name);

		//「今のクリップだけ」で書き出したファイルは、名前が違っても今のクリップに入れる
		if (clipIndex < 0 && clips.size() == 1)
		{
			clipIndex = state.currentClipIndex;
		}
		if (!state.IsValidClipIndex(clipIndex))
		{
			outSkippedNames.push_back(source.name);
			continue;
		}

		AnimationClip& clip = state.clips[clipIndex];
		state.undoStack.Record(clipIndex, clip);	//置き換える前の状態を履歴に積む
		clip.notifies_ = FitToClip(source, clip.duration_);
		++outAppliedClips;
	}
	return true;
}
