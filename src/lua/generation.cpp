#include "lua/generation.h"

#include "common/agent.h"
#include "common/config.h"
#include "common/server_manager.h"
#include "lua/runtime.h"

#include <cctype>
#include <stdexcept>

namespace
{
std::string Profile(const json& prompts)
{
    auto profile = ConfigStringOr(prompts, "profile", "auto");
    if (profile != "auto") return profile;
    const auto settings = LoadManagedSettings();
    if (!settings.enabled) return "default";
    std::string name = settings.chatModel;
    for (auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (name.find("gemma") != std::string::npos) return "gemma";
    if (name.find("qwen") != std::string::npos) return "qwen";
    if (name.find("gpt-oss") != std::string::npos || name.find("gpt_oss") != std::string::npos)
        return "gpt-oss";
    return "default";
}

std::string Section(const json& prompts, const std::string& key)
{
    const auto lines = prompts.find(key);
    if (lines == prompts.end() || !lines->is_array() || lines->empty() ||
        !std::all_of(lines->begin(), lines->end(), [](const json& line) { return line.is_string(); }))
        throw std::runtime_error("lua_prompts.json の " + key + " を確認してください。");
    std::string text;
    for (const auto& line : *lines)
    {
        if (!text.empty()) text += '\n';
        text += line.get<std::string>();
    }
    return text;
}

std::string Extract(std::string code)
{
    auto start = code.find("```");
    if (start != std::string::npos)
    {
        start = code.find('\n', start);
        if (start == std::string::npos) return {};
        ++start;
        code = code.substr(start, code.find("```", start) - start);
    }
    start = code.find_first_not_of(" \r\t\n");
    if (start == std::string::npos) return {};
    return code.substr(start, code.find_last_not_of(" \r\t\n") - start + 1);
}

std::string Check(const std::string& code)
{
    if (code.empty()) return "応答が空です。";
    LuaRuntime trial;
    auto error = trial.Start(code);
    if (!error.empty()) return error;
    constexpr float dt = 1.f / 60;
    error = trial.Frame(dt);
    if (!error.empty()) return error;

    // 入力イベントの処理と、入力を離した後の状態更新も試す。
    LuaRuntime::Input input;
    input.x = 320;
    input.y = 180;
    input.mouse[0] = {true, true};
    for (size_t i = 0; i < input.names.size(); ++i)
        if (input.names[i] == "right" || input.names[i] == "space")
            input.keys[36 + i] = {true, true};
    error = trial.Frame(dt, input);
    if (!error.empty()) return error;
    return trial.Frame(dt);
}
}

LuaGeneration GenerateLua(const std::string& text, const std::atomic<bool>& cancel,
                          std::atomic<int>& attempt)
{
    const auto prompts = LoadConfig("lua_prompts.json");
    const auto profile = Profile(prompts);
    const auto prompt = Section(prompts, "common") + "\n" + Section(prompts, profile);
    Agent agent;
    agent.name = "Lua工房";
    agent.options.disableThinking = true;
    agent.options.maxTokens = 2048;
    agent.options.temperature = 0.2f;
    agent.systemPrompt = prompt;
    LuaGeneration result;
    std::string request = text;
    for (int i = 0; i <= 2; ++i)
    {
        if (cancel) return {};
        attempt = i;
        std::string code;
        try
        {
            code = Extract(RunAgent(agent, json::array({{{"role","user"},{"content",request}}}), {}, cancel));
        }
        catch (const std::exception& e)
        {
            result.error = std::string(e.what()) + "\n" + result.error;
            return result;
        }
        if (cancel) return {};
        if (!code.empty()) result.code = code;
        result.error = Check(code);
        if (result.error.empty())
        {
            result.status = profile + "・試験実行OK";
            if (i) result.status += "（自動修正" + std::to_string(i) + "回）";
            return result;
        }
        if (i < 2)
        {
            agent.systemPrompt = prompt + "\n" + Section(prompts, "repair");
            request = "元の依頼：" + text + "\nエラー：" + result.error + "\n前のコード：\n" + result.code;
        }
    }
    result.error = profile + "・自動修正2回後もエラー：" + result.error;
    return result;
}
