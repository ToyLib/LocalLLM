#pragma once

#include <atomic>
#include <string>

struct LuaGeneration
{
    std::string code;
    std::string error;
    std::string status;
};

LuaGeneration GenerateLua(const std::string& text, const std::atomic<bool>& cancel,
                          std::atomic<int>& attempt);
