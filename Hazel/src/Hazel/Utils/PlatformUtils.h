#pragma once

#include <string>

namespace Hazel {

	class FileDialogs
	{
	public:
		// These return empty strings if cancelled
		static std::string OpenFile(const char* filter);
		static std::string SaveFile(const char* filter);
		static std::string SaveFileInDirectory(const char* filter, const std::filesystem::path& initialDirectory);
	};

	class Time
	{
	public:
		static float GetTime();
	};

}
