from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = (ROOT / ".github" / "workflows" / "build.yml").read_text(encoding="utf-8")


class ReleaseWorkflowContractTests(unittest.TestCase):
    def test_pluginval_action_uses_a_published_matching_tag(self):
        refs = re.findall(
            r"(?m)^\s+uses:\s*Tracktion/pluginval/validate@([^\s#]+)\s*$",
            WORKFLOW,
        )
        self.assertEqual(refs, ["v2.0.0-beta3"])
        self.assertRegex(
            WORKFLOW,
            r"(?m)^\s+pluginval-version:\s*v2\.0\.0-beta3\s*$",
        )

    def test_windows_pluginval_does_not_depend_on_unzip(self):
        self.assertIn("Expand-Archive -LiteralPath $zip", WORKFLOW)
        self.assertIn("releases/download/v2.0.0-beta3/pluginval_Windows.zip", WORKFLOW)
        self.assertIn("pluginval-path: ${{ steps.pluginval-setup.outputs.path }}", WORKFLOW)
        self.assertIn("strictness-level: 5", WORKFLOW)
        self.assertLess(WORKFLOW.index("Prepare pinned Windows pluginval"),
                        WORKFLOW.index("Validate VST3 with pluginval strictness 5"))

    def test_windows_release_build_waits_for_offline_dsp_gate_before_publish(self):
        build = re.search(
            r"(?ms)^  build:\n(.*?)(?=^  [a-zA-Z0-9_-]+:\n|\Z)",
            WORKFLOW,
        )
        self.assertIsNotNone(build)
        self.assertRegex(build.group(1), r"(?m)^\s+needs:\s*\[blender-assets,\s*classic-regression\]\s*$")
        self.assertIn("SKELLYTUNE_REQUIRE_BLENDER_ASSETS=ON", build.group(1))
        self.assertIn("SKELLYTUNE_ENABLE_3D_RIG=${{ github.event_name == 'pull_request' && 'ON' || 'OFF' }}", build.group(1))
        self.assertIn("tests/rig3d_regression.cpp", WORKFLOW)
        dsp = re.search(
            r"(?ms)^  dsp-regression:\n(.*?)(?=^  [a-zA-Z0-9_-]+:\n|\Z)",
            WORKFLOW,
        )
        self.assertIsNotNone(dsp)
        for required in (
            "SKELLYTUNE_DSP_TESTS_ONLY=ON",
            "cmake --build build-dsp",
            "ctest --test-dir build-dsp",
        ):
            self.assertIn(required, dsp.group(1))
        publish = re.search(r"(?ms)^  publish:\n(.*)\Z", WORKFLOW)
        self.assertIsNotNone(publish)
        self.assertRegex(publish.group(1), r"(?m)^\s+needs:\s*\[build,\s*dsp-regression\]\s*$")

    def test_preview_scoped_to_owner_pr_and_public_release_stays_blocked(self):
        upload = re.search(
            r"(?ms)^      - name: Upload verified Windows VST3 preview\n(.*?)(?=^      - name:|^  publish:)",
            WORKFLOW,
        )
        self.assertIsNotNone(upload)
        for condition in (
            "github.event_name == 'pull_request'",
            "github.event.pull_request.number == 10",
            "github.event.pull_request.head.repo.full_name == github.repository",
            "github.event.pull_request.head.ref == 'fix/skellytune-og-trusted-motion-20261122'",
            "github.repository == 'skellyruno/skell-autotune-vst'",
        ):
            self.assertIn(condition, upload.group(1))
        self.assertIn("retention-days: 7", upload.group(1))
        self.assertIn("python scripts/prepare_preview_sources.py --build build --output artifacts/preview-source", WORKFLOW)
        self.assertLess(WORKFLOW.index("Assemble matching preview source and license materials"),
                        WORKFLOW.index("Upload verified Windows VST3 preview"))
        self.assertIn("Block public release until MetaTune linked-source licensing is approved", WORKFLOW)
        publish = re.search(r"(?ms)^  publish:\n(.*)\Z", WORKFLOW)
        self.assertIn("if: ${{ false }}", publish.group(1))

    def test_superseded_cancellation_excludes_protected_refs(self):
        self.assertIn("github.event_name == 'pull_request'", WORKFLOW)
        for required in (
            "github.event.pull_request.head.ref != 'main'",
            "github.event.pull_request.head.ref != 'master'",
            "github.event.pull_request.head.ref != 'production'",
            "!startsWith(github.event.pull_request.head.ref, 'release/')",
            "github.event.pull_request.base.ref != 'production'",
            "!startsWith(github.event.pull_request.base.ref, 'release/')",
        ):
            self.assertIn(required, WORKFLOW)


if __name__ == "__main__":
    unittest.main()
