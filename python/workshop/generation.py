"""モデル選択、生成、独立した Lua 環境での試験実行と修正。"""

import re
from dataclasses import dataclass

from common import config, server_manager
from common.agent import Agent, run_agent
from common.llm_client import CancelToken, LLMOptions
from workshop.runtime import KEY_BITS, LuaRuntime, Runtime


@dataclass
class Result:
    code: str = ""
    error: str = ""
    status: str = ""


def profile_for(profile: str, model: str) -> str:
    if profile != "auto":
        return profile
    name = model.lower().replace("gpt_oss", "gpt-oss")
    return next((p for p in ("gemma", "qwen", "gpt-oss") if p in name), "default")


def check(code: str) -> str:
    if not code.strip():
        return "応答が空です。"
    if LuaRuntime is None:
        return ""
    try:
        trial = Runtime(code)
        trial.frame(1/60)
        bits = KEY_BITS["right"] | KEY_BITS["space"]
        trial.frame(1/60, 320, 180, bits, bits, 1, 1)
        trial.frame(1/60)
    except Exception as exc:
        return (str(exc) or type(exc).__name__).split("stack traceback:")[0].strip()[:500]
    return ""


def generate(text: str, cancel: CancelToken, progress) -> Result:
    prompts = config.load("lua_prompts.json")
    settings = server_manager.load_managed_settings()
    profile = profile_for(prompts.get("profile", "auto"), settings.chat_model if settings.enabled else "")

    def section(key):
        lines = prompts.get(key)
        if not isinstance(lines, list) or not lines or not all(isinstance(s, str) for s in lines):
            raise ValueError(f"lua_prompts.json の {key} を確認してください。")
        return "\n".join(lines)

    prompt = section("common") + "\n" + section(profile)
    agent = Agent("Lua工房", prompt, LLMOptions(max_tokens=2048, temperature=0.2, disable_thinking=True))
    result = Result()
    request = text
    for attempt in range(3):
        if cancel.is_set():
            return Result()
        progress(f"{profile}・" + (f"自動修正中 {attempt}/2" if attempt else "生成中…"))
        try:
            answer = run_agent(agent, [{"role": "user", "content": request}], None, cancel)
        except Exception as exc:
            result.error = f"{exc}\n{result.error}".strip()
            return result
        if cancel.is_set():
            return Result()
        block = re.search(r"```[^\n]*\n(.*?)(?:```|$)", answer, re.S)
        code = (block.group(1) if block else answer).strip()
        if code:
            result.code = code
        result.error = check(code)
        if not result.error:
            label = "試験実行OK" if LuaRuntime else "未検証（Lupaなし）"
            result.status = f"{profile}・{label}" + (f"（自動修正{attempt}回）" if attempt else "")
            return result
        if attempt < 2:
            agent.system_prompt = prompt + "\n" + section("repair")
            request = f"元の依頼：{text}\nエラー：{result.error}\n前のコード：\n{result.code}"
    result.error = f"{profile}・自動修正2回後もエラー：{result.error}"
    return result
