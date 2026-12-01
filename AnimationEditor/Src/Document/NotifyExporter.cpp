#include "NotifyExporter.h"
#include<algorithm>
#include<cstdio>
#include<fstream>

namespace
{
	//JSONの文字列として書く("で囲み、"や\や改行などの特別な文字はエスケープする)
	std::string Quote(const std::string& text)
	{
		std::string out = "\"";
		for (const char c : text)
		{
			switch (c)
			{
			case '"':  out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n";  break;
			case '\r': out += "\\r";  break;
			case '\t': out += "\\t";  break;
			default:
				if (static_cast<unsigned char>(c) < 0x20)
				{
					//その他の制御文字は \u00XX の形で書く
					char escaped[8];
					std::snprintf(escaped, sizeof(escaped), "\\u%04x", static_cast<unsigned char>(c));
					out += escaped;
				}
				else
				{
					out += c;	//UTF-8の日本語などはそのまま
				}
				break;
			}
		}
		out += "\"";
		return out;
	}

	//時刻を小数点以下4桁の文字列にする(1/60秒の違いが分かる細かさ)
	std::string Number(float value)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%.4f", value);
		return text;
	}

	//時刻を、クリップの長さに対する割合(0～1)にする(長さが0のクリップは0)
	float ToRate(float time, float duration)
	{
		return (duration > 0.0f) ? time / duration : 0.0f;
	}

	//---------- 各部分 ----------

	//通知1つ分(秒と、クリップの長さに対する割合の両方を書く)
	std::string NotifyToJson(const AnimNotify& notify, float duration)
	{
		std::string json = "{ \"name\": " + Quote(notify.name) + ", \"arg\": " + Quote(notify.arg);
		if (notify.IsRange())
		{
			json += ", \"type\": \"range\", \"start\": " + Number(notify.startTime)
				+ ", \"end\": " + Number(notify.endTime)
				+ ", \"startRate\": " + Number(ToRate(notify.startTime, duration))
				+ ", \"endRate\": " + Number(ToRate(notify.endTime, duration));
		}
		else
		{
			json += ", \"type\": \"instant\", \"time\": " + Number(notify.startTime)
				+ ", \"timeRate\": " + Number(ToRate(notify.startTime, duration));
		}
		return json + " }";
	}

	//クリップ1つ分(通知は開始の時刻の順に並べる)
	std::string ClipToJson(const AnimationClip& clip)
	{
		std::vector<AnimNotify> notifies = clip.notifies_;
		std::stable_sort(notifies.begin(), notifies.end(),
			[](const AnimNotify& a, const AnimNotify& b) { return a.startTime < b.startTime; });

		std::string json = "    {\n";
		json += "      \"name\": " + Quote(clip.name_) + ",\n";
		json += "      \"duration\": " + Number(clip.duration_) + ",\n";
		json += "      \"notifies\": [";
		for (size_t i = 0; i < notifies.size(); ++i)
		{
			json += (i == 0) ? "\n" : ",\n";
			json += "        " + NotifyToJson(notifies[i], clip.duration_);
		}
		json += notifies.empty() ? "]\n" : "\n      ]\n";
		return json + "    }";
	}
}

std::string NotifyExporter::ToJson(const std::vector<AnimationClip>& clips)
{
	std::string json = "{\n  \"clips\": [";
	for (size_t i = 0; i < clips.size(); ++i)
	{
		json += (i == 0) ? "\n" : ",\n";
		json += ClipToJson(clips[i]);
	}
	json += clips.empty() ? "]\n" : "\n  ]\n";
	return json + "}\n";
}

bool NotifyExporter::Export(const std::string& filePath, const std::vector<AnimationClip>& clips, std::string& outError)
{
	if (clips.empty())
	{
		outError = "書き出すクリップがありません";
		return false;
	}

	//改行コードを勝手に変えられないよう、バイナリで書く
	std::ofstream file(filePath, std::ios::binary);
	if (!file)
	{
		outError = "ファイルを開けませんでした\n" + filePath;
		return false;
	}
	const std::string json = ToJson(clips);
	file.write(json.data(), static_cast<std::streamsize>(json.size()));
	if (!file)
	{
		outError = "ファイルに書き込めませんでした\n" + filePath;
		return false;
	}
	return true;
}