#pragma once
#include "common/tab.h"
#include "lua/runtime.h"
#include "lua/generation.h"

#include <atomic>
#include <future>

class LuaWorkshop final : public Tab
{
public:
    LuaWorkshop();
    ~LuaWorkshop() override { Shutdown(); }
    const char* Label() const override { return "Lua工房"; }
    bool IsAnimating() const override { return runtime.Running(); }
    void Draw(const UiContext&) override;
    void Shutdown() override;

private:
    LuaRuntime runtime;
    int lastControlFrame = -1;
    std::string input, source, error;
    std::atomic<bool> cancel{false};
    std::atomic<int> attempt{0};
    std::string status;
    std::future<LuaGeneration> request;
};
