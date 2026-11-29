#include "FileDrop.h"
#include<DxLib.h>
#include<filesystem>
#include<algorithm>
#include<cctype>

std::vector<std::string> FileDrop::TakeDroppedFiles(void)
{
	std::vector<std::string> files;
	char path[MAX_PATH];
	while (GetDragFilePath(path, sizeof(path)) == 0)
	{
		files.emplace_back(path);
	}
	return files;
}

bool FileDrop::IsFbxFile(const std::string& path)
{
	//Šg’£q‚Í¬•¶š‚É‚»‚ë‚¦‚Ä”äŠr‚·‚é(.FBX ‚â .Fbx ‚àó‚¯•t‚¯‚é)
	std::string ext = std::filesystem::path(path).extension().string();
	std::transform(ext.begin(), ext.end(), ext.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return ext == ".fbx";
}
