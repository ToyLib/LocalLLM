#include "lua/workshop.h"
#include "common/agent.h"
#include "common/ime.h"
#include "common/server_manager.h"
#include "common/widgets.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

namespace
{
constexpr auto Example = R"(local t = 0

function update(dt)
    t = t + dt
end

function draw()
    clear(18, 24, 44)
    for i = 12, 0, -1 do
        local a = t * 2 - i * 0.08
        local x = 320 + 240 * math.sin(a)
        local y = 180 + 120 * math.sin(2*a)
        circle(x, y, 20-i, 60, 220-i*14, 255-i*14)
    end
end)";

constexpr auto CatchGame = R"(-- 星を8個キャッチ！ ミスは3回まで
-- 左右キー / A・D / 左ドラッグ
-- スペースかクリックで再挑戦
local x, sx, sy = 320, 320, 0
local score, lives = 0, 3

function update(dt)
    if lives == 0 or score == 8 then
        if keyPressed("space") or mousePressed() then
            score, lives, x, sx, sy = 0, 3, 320, 320, 0
        end
        return
    end
    if key("left") or key("a") then x = x - 420*dt end
    if key("right") or key("d") then x = x + 420*dt end
    if mouse() then x = mouseX end
    x = math.max(48, math.min(592, x))
    sy = sy + (155 + 24*score)*dt
    if sy >= 304 then
        if math.abs(sx-x) <= 58 then
            score = score + 1
        else
            lives = lives - 1
        end
        sx, sy = math.random(32,608), 0
    end
end

function draw()
    clear(13,20,46)
    for i=1,45 do
        circle(i*173%640,i*83%360,2,48,66,106)
    end
    for i=1,8 do
        rect(14+i*24,18,18,8,48,66,106)
        if i<=score then rect(14+i*24,18,18,8,255,202,68) end
    end
    for i=1,lives do circle(624-i*22,22,7,255,98,125) end
    rect(x-48,316,96,10,78,224,220)
    if score==8 then
        rect(200,148,240,64,38,173,139)
        for i=1,8 do circle(194+i*28,180,9,255,226,99) end
    elseif lives==0 then
        line(280,140,360,220,255,98,125)
        line(280,220,360,140,255,98,125)
    else
        circle(sx,sy,12,255,185,52)
        rect(sx-2,sy-17,4,34,255,238,139)
        rect(sx-17,sy-2,34,4,255,238,139)
    end
end)";

std::string Generate(std::string prompt, const std::atomic<bool>& cancel)
{
    Agent agent;
    agent.name = "Lua工房";
    agent.options.disableThinking = true;
    agent.options.maxTokens = 2048;
    agent.options.temperature = 0.2f;
    agent.systemPrompt = R"(Lua 5.4 の完成した短いスクリプトだけを出力。説明、Markdownは不要。
グローバル関数 function draw() を必ず定義。毎フレーム自動で呼ばれる。ループで待たない。
動かす場合は function update(dt) で状態を更新。dt は秒。初期化は関数の外。
左上原点、右下方向が正、width=640, height=360。draw内で使える描画APIは次の4つのみ。
clear(r,g,b), circle(x,y,半径,r,g,b), rect(x,y,幅,高さ,r,g,b), line(x1,y1,x2,y2,r,g,b)
色は各0〜255。円と矩形は塗りつぶし。描画は毎フレーム合計1024回以内。
入力はupdate内で読む。key("left") は押している間、keyPressed("space") は押した瞬間だけtrue。
キー名は left/right/up/down/space/enter または小文字a-zと数字0-9の文字列。
mouseX, mouseY は座標変数（領域外は両方-1）。mouse("left") は押している間、mousePressed("left") はクリックした瞬間だけtrue。ボタン名はleft/right/middle。
ゲームは操作と当たり判定を実装。文字描画はないので得点は図形で示す。
標準関数は math, pairs, ipairs, next, type, tonumber, tostring, select のみ。table.insertの代わりに t[#t+1]=v を使う。
動く例（位置・速度は関数の外で一度だけ設定。draw 内で初期化しない）:
local x, vx = 40, 120
function update(dt)
    x = x + vx * dt
    if x > width-20 or x < 20 then vx = -vx end
end
function draw()
    clear(12,18,30)
    circle(x,180,20,60,180,255)
end
ユーザーの要望に合わせて変更し、省略せず出力。)";
    auto code = RunAgent(agent, json::array({{{"role","user"},{"content",prompt}}}), {}, cancel);
    auto start = code.find("```");
    if (start != std::string::npos)
    {
        start = code.find('\n', start);
        if (start == std::string::npos) throw std::runtime_error("コードを取得できません。");
        ++start;
        code = code.substr(start, code.find("```", start) - start);
    }
    if (code.find_first_not_of(" \r\t\n") == std::string::npos)
        throw std::runtime_error("応答が空です。");
    return code;
}

LuaRuntime::Input ReadControls(ImVec2 origin, float scale, int& lastFrame)
{
    LuaRuntime::Input controls;
    const int frame = ImGui::GetFrameCount();
    const bool hovered = ImGui::IsItemHovered();
    const bool click = ImGui::IsMouseClicked(0) || ImGui::IsMouseClicked(1) || ImGui::IsMouseClicked(2);
    const bool active = click ? hovered : lastFrame == frame - 1 && ImGui::IsItemFocused();
    if (!active || !ImGui::IsWindowFocused() || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        lastFrame = -1;
        return controls;
    }
    lastFrame = frame;
    // 矢印やスペースでエディターやボタンにフォーカスが移らないようにする。
    constexpr ImGuiKey special[] = {ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow,
                                    ImGuiKey_DownArrow, ImGuiKey_Space, ImGuiKey_Enter};
    static_assert(std::size(special) == LuaRuntime::Input::names.size());
    for (size_t i = 0; i < controls.keys.size(); ++i)
    {
        ImGuiKey key = i < 26 ? ImGuiKey(ImGuiKey_A + i) :
                       i < 36 ? ImGuiKey(ImGuiKey_0 + (i - 26)) : special[i - 36];
        if (i >= 36) ImGui::SetKeyOwner(key, ImGui::GetItemID());
        controls.keys[i] = {ImGui::IsKeyDown(key), ImGui::IsKeyPressed(key, false)};
    }
    if (hovered)
    {
        const auto pos = ImGui::GetMousePos();
        controls.x = (pos.x - origin.x) / scale;
        controls.y = (pos.y - origin.y) / scale;
        for (int i = 0; i < 3; ++i)
            controls.mouse[i] = {ImGui::IsMouseDown(i), ImGui::IsMouseClicked(i)};
    }
    return controls;
}

void Preview(const LuaRuntime& runtime, ImVec2 p, float scale)
{
    auto* draw = ImGui::GetWindowDrawList();
    auto point = [&](float x, float y) { return ImVec2(p.x + scale*x, p.y + scale*y); };
    const auto end = point(640, 360);
    draw->PushClipRect(p, end, true);
    draw->AddRectFilled(p, end, IM_COL32(18, 24, 44, 255));
    for (size_t i = 0; i < runtime.count; ++i)
    {
        const auto& c = runtime.commands[i];
        auto color = IM_COL32(c.r, c.g, c.blue, 255);
        auto pos = point(c.x, c.y);
        switch (c.shape)
        {
        case LuaRuntime::Clear: draw->AddRectFilled(p, end, color); break;
        case LuaRuntime::Circle: draw->AddCircleFilled(pos, c.a * scale, color, 24); break;
        case LuaRuntime::Rect: draw->AddRectFilled(pos, point(c.x+c.a, c.y+c.b), color); break;
        case LuaRuntime::Line: draw->AddLine(pos, point(c.a, c.b), color, std::max(scale, 1.f)); break;
        }
    }
    draw->PopClipRect();
}
}

LuaWorkshop::LuaWorkshop() : source(Example) {}

void LuaWorkshop::Shutdown()
{
    cancel = true;
    if (request.valid()) request.wait();
    runtime.Stop();
}

void LuaWorkshop::Draw(const UiContext& context)
{
    if (request.valid() && request.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            auto result = request.get();
            if (!cancel) source = std::move(result);
        }
        catch (const std::exception& e)
        {
            if (!cancel) error = e.what();
        }
    }
    bool busy = request.valid();
    const bool online = IsChatServerAvailable();
    ImGui::SetNextItemWidth(-ui::ButtonWidth("生成") - ImGui::GetStyle().ItemSpacing.x);
    bool enter = ImGui::InputTextWithHint("##prompt", "例：矢印キーで動いて星を集めるゲーム", &input,
        ImGuiInputTextFlags_EnterReturnsTrue | (busy ? ImGuiInputTextFlags_ReadOnly : 0));
    ImGui::SameLine();
    bool ready = !busy && online && input.find_first_not_of(" \t\r\n") != std::string::npos;
    bool clicked = ui::Button("生成", ready);
    DrawComposition();
    if ((clicked || enter) && ready)
    {
        runtime.Stop();
        error.clear();
        cancel = false;
        try
        {
            request = std::async(std::launch::async, Generate, input, std::cref(cancel));
            busy = true;
        }
        catch (const std::exception& e) { error = e.what(); }
    }

    if (ui::Button(runtime.Running() ? "再実行" : "実行", !busy))
        error = runtime.Start(source);
    ImGui::SameLine();
    if (ui::Button("停止", runtime.Running() || busy))
    {
        cancel = true;
        runtime.Stop();
    }
    ImGui::SameLine();
    if (ui::Button("サンプルに戻す", !busy))
    {
        runtime.Stop();
        error.clear();
        source = Example;
    }
    ImGui::SameLine();
    if (ui::Button("星キャッチ", !busy))
    {
        source = CatchGame;
        error = runtime.Start(source);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", busy ? "生成中…" : runtime.Running() ? "実行中" :
        online ? "生成するとコードが置き換わります" : "LLM未接続・手動実行できます");

    if (runtime.Running())
        ImGui::TextDisabled("%s", source == CatchGame ?
            "画面をクリック / 左右キー・左ドラッグで移動 / スペースで再挑戦" :
            "プレビューをクリックして操作 / Esc で解除");
    if (!error.empty()) ui::WrappedColored(context.colors.error, error);
    auto space = ImGui::GetContentRegionAvail();
    float w = std::max(1.f, space.x * 0.46f);
    ImGui::InputTextMultiline("##lua", &source, {w, std::max(1.f, space.y)},
        ImGuiInputTextFlags_AllowTabInput | (busy ? ImGuiInputTextFlags_ReadOnly : 0));
    ImGui::SameLine();
    float scale = std::min(ImGui::GetContentRegionAvail().x / 640, space.y / 360);
    if (scale <= 0) return;
    auto origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##preview", {640*scale, 360*scale},
        ImGuiButtonFlags_EnableNav | ImGuiButtonFlags_MouseButtonLeft |
        ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    if (runtime.Running())
    {
        auto controls = ReadControls(origin, scale, lastControlFrame);
        error = runtime.Frame(std::min(ImGui::GetIO().DeltaTime, 0.05f), controls);
    }
    Preview(runtime, origin, scale);
    if (lastControlFrame == ImGui::GetFrameCount())
        ImGui::GetWindowDrawList()->AddRect(origin, ImGui::GetItemRectMax(),
            IM_COL32(78,224,220,255), 0.f, 2.f);
}
