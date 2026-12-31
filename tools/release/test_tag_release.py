"""Offline tests for tagged releases. Run with python3 tools/release/test_tag_release.py."""

import os
import json
import tag_assets as release
import unittest
from unittest.mock import patch

import release_gate as gate


def unassigned(name):
    return dict(id=1, name=name, conclusion="cancelled", runner_id=0, runner_name="",
                labels=["macos-15"], steps=[])


SHORTAGE = [dict(annotation_level="failure", message=gate.NO_RUNNER),
            dict(annotation_level="notice", message=gate.CAPACITY)]


class GateTests(unittest.TestCase):
    def test_ios_is_advisory(self):
        jobs = [dict(name=n, conclusion="success") for n in gate.CHECKS]
        self.assertEqual(gate.CHECKS, {"android", "desktop (windows-2022)", "desktop (ubuntu-24.04)",
                                       "desktop (macos-15)"})
        self.assertEqual(gate.check_jobs("repo", jobs), "passed")
        for state in (None, "failure", "cancelled", "skipped", "success"):
            self.assertEqual(gate.check_jobs("repo", jobs + [dict(name="ios", conclusion=state)]), "passed")

    @patch.object(gate, "api", return_value=SHORTAGE)
    def test_checks(self, api):
        jobs = [dict(name=n, conclusion="success") for n in gate.CHECKS - {gate.MAC_CHECK}]
        self.assertEqual(gate.check_jobs("repo", jobs), "blocked")
        jobs.append(unassigned(gate.MAC_CHECK))
        self.assertEqual(gate.check_jobs("repo", jobs), "mac-capacity")
        self.assertEqual(gate.check_jobs("repo", jobs + [dict(name="ios", conclusion=None)]), "mac-capacity")
        jobs[-1]["conclusion"] = "success"
        self.assertEqual(gate.check_jobs("repo", jobs), "passed")
        jobs = [unassigned("android") if j["name"] == "android" else j for j in jobs]
        self.assertEqual(gate.check_jobs("repo", jobs), "blocked")

    @patch.object(gate, "api")
    def test_pending_mac_needs_its_own_successful_tag_package(self, api):
        checks = [dict(name=n, conclusion="success") for n in gate.CHECKS - {gate.MAC_CHECK}]
        mac = unassigned(gate.MAC_CHECK) | dict(status="queued", conclusion=None)
        package = dict(name=gate.MAC_PACKAGE, conclusion="success")
        self.assertEqual(gate.check_jobs("repo", checks + [mac]), "blocked")
        api.assert_not_called()
        invalid = [[], [package, package], [dict(name="other", conclusion="success")]]
        invalid.extend([package | dict(conclusion=c)] for c in (None, "skipped", "cancelled", "failure"))
        for packages in invalid:
            api.return_value = {"jobs": packages}
            self.assertEqual(gate.check_jobs("repo", checks + [mac], "42"), "blocked")
        api.return_value = {"jobs": [package]}
        for status in ("queued", "in_progress"):
            jobs = checks + [mac | dict(status=status)]
            self.assertEqual(gate.check_jobs("repo", jobs, "42"), "mac-pending")
            api.assert_called_with("repo", "actions/runs/42/jobs?per_page=100")
        for name in gate.CHECKS:
            for result in ("failure", "cancelled", "skipped"):
                jobs = [j | dict(conclusion=result, runner_id=1) if j["name"] == name else j
                        for j in checks + [mac]]
                self.assertEqual(gate.check_jobs("repo", jobs, "42"), "blocked")
        self.assertEqual(gate.check_jobs("repo", checks, "42"), "blocked")

    @patch.object(gate, "api", return_value=SHORTAGE)
    def test_no_exemption_for_other_cancellations_or_failures(self, api):
        job = unassigned(gate.MAC_CHECK)
        for change in [dict(steps=[{"conclusion": "failure"}]), dict(runner_id=25),
                       dict(runner_name="studio"), dict(labels=["self-hosted", "gt3r-macos"]),
                       dict(conclusion=None), dict(conclusion="skipped")]:
            self.assertFalse(gate.capacity_only("repo", job | change))
        api.assert_not_called()
        for annotations in ([], SHORTAGE[:1], SHORTAGE[1:], SHORTAGE + [
                dict(annotation_level="failure", message="Build failed")]):
            api.return_value = annotations
            self.assertFalse(gate.capacity_only("repo", job))

    @patch.object(gate, "api", return_value=SHORTAGE)
    def test_matrix(self, api):
        jobs = [dict(name=f"package ({i})", conclusion="success") for i in range(4)]
        jobs.append(unassigned(gate.MAC_PACKAGE))
        self.assertFalse(gate.package_jobs("repo", jobs))
        with self.assertRaises(SystemExit):
            gate.package_jobs("repo", jobs[1:])
        jobs[0]["conclusion"] = "failure"
        with self.assertRaises(SystemExit):
            gate.package_jobs("repo", jobs)
        jobs[0]["conclusion"] = "success"
        jobs[-1]["runner_id"] = 3
        with self.assertRaises(SystemExit):
            gate.package_jobs("repo", jobs)
        jobs[-1]["conclusion"] = "success"
        self.assertTrue(gate.package_jobs("repo", jobs))


# The release's packages as docs/BUILDING.md lists them.
MAC = "gt4r-macos-arm64.zip"
OTHERS = {"gt4r-windows-x64.zip", "gt4r-windows-x64-vr.zip", "gt4r-linux-x86_64.tar.gz",
          "gt4r-linux-x86_64.AppImage", "gt4r-linux-arm64-vr.AppImage", "gt4r-android.apk",
          "gt4r-quest.apk"}


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.assets = [{"name": n, "digest": "sha256:" + "a"*64} for n in OTHERS]
        self.manifest = "".join("a"*64 + f"  {n}\n" for n in sorted(OTHERS))

    def test_expected_files(self):
        release.validate(OTHERS | {MAC}, True)
        release.validate(OTHERS, False)
        for missing in OTHERS:
            with self.assertRaises(SystemExit):
                release.validate(OTHERS - {missing}, False)
        with self.assertRaises(SystemExit):
            release.validate(OTHERS, True)

    def test_published_asset_checks(self):
        release.check_published(self.assets, self.manifest)
        with self.assertRaises(SystemExit):
            release.check_published(self.assets, self.manifest.replace("a"*64, "b"*64))
        with self.assertRaises(SystemExit):
            release.check_published(self.assets + [{"name": MAC, "digest": "old"}], self.manifest)

    @patch.dict(os.environ, GITHUB_SHA="abc", GITHUB_REF="refs/tags/v1",
                GITHUB_EVENT_NAME="push", GITHUB_RUN_ATTEMPT="2")
    @patch.object(release, "api", return_value={"sha": "abc"})
    @patch.object(release.subprocess, "check_output")
    @patch.object(release.subprocess, "run")
    def test_late_zip_only(self, run, output, api):
        view = json.dumps(dict(assets=self.assets, isDraft=False, isImmutable=False))
        output.side_effect = [view, self.manifest, view, view]
        release.upload("repo", "v1", release.MAC)
        run.assert_called_once_with(["gh", "release", "upload", "v1", release.MAC, "--repo", "repo"], check=True)
        with self.assertRaises(SystemExit):
            release.upload("repo", "v1", "gt4r-android.apk")
        api.return_value = {"sha": "moved"}
        with self.assertRaises(SystemExit):
            release.upload("repo", "v1", release.MAC)
        run.assert_called_once()


if __name__ == "__main__":
    unittest.main()
