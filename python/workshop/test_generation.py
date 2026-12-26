"""生成と自動修正のテスト。通信は行わない。"""

import json
import unittest
from unittest.mock import patch

from common.llm_client import CancelToken
from common.server_manager import ManagedSettings
from workshop.generation import generate, profile_for
from workshop.runtime import ROOT

VALID = "function draw() clear(1,2,3) end"


class GenerationTests(unittest.TestCase):
    def setUp(self):
        prompts = json.loads((ROOT.parents[1] / "config/lua_prompts.json").read_text(encoding="utf8"))
        self.prompts = prompts
        self.token = CancelToken()
        self.progress = []
        self.settings = ManagedSettings(enabled=True, chat_model="ggml-org/Gemma-3-GGUF")
        for target, value in (("config.load", prompts),
                              ("server_manager.load_managed_settings", self.settings)):
            mock = patch("workshop.generation." + target, return_value=value)
            mock.start()
            self.addCleanup(mock.stop)

    def run_generation(self):
        return generate("赤いボール", self.token, self.progress.append)

    def test_profiles(self):
        for model, expected in (("Qwen3", "qwen"), ("Gemma-3", "gemma"),
                                ("GPT-OSS-20B", "gpt-oss"), ("other", "default")):
            self.assertEqual(profile_for("auto", model), expected)
        self.assertEqual(profile_for("qwen", "gemma"), "qwen")

    @patch("workshop.generation.run_agent")
    def test_repairs_syntax_and_input_error(self, agent):
        broken = 'function draw() if keyPressed("space") then missing() end end'
        agent.side_effect = ["bad syntax", broken, f"```lua\n{VALID}\n```"]
        result = self.run_generation()
        self.assertEqual(result.code, VALID)
        self.assertFalse(result.error)
        self.assertIn("自動修正2回", result.status)
        self.assertEqual(len(self.progress), 3)
        request = agent.call_args.args[1][0]["content"]
        self.assertIn("赤いボール", request)
        self.assertIn(broken, request)
        self.assertIn("nil value", request)
        self.assertNotIn("bad syntax", request)
        self.assertIn(self.prompts["gemma"][0], agent.call_args.args[0].system_prompt)

    @patch("workshop.generation.run_agent")
    def test_limit(self, agent):
        agent.side_effect = ["while true do end", "function draw() print(1) end", "bad syntax"]
        result = self.run_generation()
        self.assertEqual(agent.call_count, 3)
        self.assertTrue(result.error)
        self.assertEqual(result.code, "bad syntax")

    @patch("workshop.generation.run_agent")
    def test_cancel(self, agent):
        def stop(*args):
            self.token.cancel()
            return "bad syntax"
        agent.side_effect = stop
        self.assertFalse(self.run_generation().code)
        self.assertEqual(agent.call_count, 1)

    @patch("workshop.generation.run_agent")
    def test_transport_failure(self, agent):
        agent.side_effect = ["bad syntax", RuntimeError("offline")]
        result = self.run_generation()
        self.assertIn("offline", result.error)
        self.assertEqual(result.code, "bad syntax")
        self.assertEqual(agent.call_count, 2)

    @patch("workshop.generation.run_agent", return_value=VALID)
    def test_external(self, agent):
        self.settings.enabled = False
        self.assertIn("default", self.run_generation().status)
        self.prompts["profile"] = "qwen"
        self.assertIn("qwen", self.run_generation().status)
        self.assertEqual(agent.call_count, 2)
