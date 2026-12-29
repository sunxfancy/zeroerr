#!/usr/bin/env python3
"""Check JSON, JUnit, TAP, and listing exports from the reporter fixture."""

import json
import os
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


def run(exe, args, cwd):
    completed = subprocess.run(
        [exe] + args,
        cwd=cwd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True,
    )
    return completed


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def case_map(report):
    return {item["name"]: item for item in report["tests"]}


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: verify.py <fixture-executable>")
    exe = os.path.abspath(sys.argv[1])
    work = tempfile.mkdtemp(prefix="zeroerr-reporter-")

    listing = run(exe, ["--list-test-cases", "--list-format=json"], work)
    require(listing.returncode == 0, "json listing failed: " + listing.stderr)
    listed = json.loads(listing.stdout)
    names = [item["name"] for item in listed]
    require("export.pass" in names, "json listing missing export.pass")
    require("export.fail" in names, "json listing missing export.fail")
    require("export.skip" not in names, "json listing should omit skipped cases")

    json_out = os.path.join(work, "report.json")
    json_run = run(
        exe,
        ["--reporters=json", "--out=" + json_out, "--log-to-report", "--no-color"],
        work,
    )
    require(json_run.returncode == 1, "json reporter should fail the fixture")
    require(json_run.stdout.strip() == "", "json --out should keep stdout empty")
    with open(json_out, "r") as handle:
        report = json.load(handle)
    cases = case_map(report)
    require(cases["export.pass"]["status"] == "passed", "export.pass should pass")
    require(cases["export.fail"]["status"] == "failed", "export.fail should fail")
    require(cases["export.skip"]["status"] == "skipped", "export.skip should skip")
    require(cases["export.sub"]["status"] == "passed", "export.sub should pass")
    require(cases["export.sub"]["subcases"], "export.sub should export nested subcases")
    require(cases["export.sub"]["subcases"][0]["name"] == "inner", "missing inner subcase")
    require(cases["export.pass"]["logs"], "log-to-report should capture logs")
    require(report["summary"]["failed"] >= 1, "json summary should count failures")
    require(report["summary"]["skipped"] >= 1, "json summary should count skips")
    require("duration" in cases["export.pass"], "json cases should include duration")

    junit_out = os.path.join(work, "report.xml")
    junit_run = run(exe, ["--reporters=junit", "--out=" + junit_out, "--no-color"], work)
    require(junit_run.returncode == 1, "junit reporter should fail the fixture")
    tree = ET.parse(junit_out)
    root = tree.getroot()
    require(root.tag == "testsuites", "junit root should be testsuites")
    suite = root.find("testsuite")
    require(suite is not None, "junit report missing testsuite")
    junit_cases = {node.get("name"): node for node in suite.findall("testcase")}
    require(junit_cases["export.pass"].find("failure") is None, "passing junit case has failure")
    require(junit_cases["export.fail"].find("failure") is not None, "failing junit case missing failure")
    require(junit_cases["export.skip"].find("skipped") is not None, "skipped junit case missing skipped")
    require(int(suite.get("failures")) >= 1, "junit suite should count failures")
    require(int(suite.get("skipped")) >= 1, "junit suite should count skips")

    tap_run = run(exe, ["--reporters=tap", "--no-color"], work)
    require(tap_run.returncode == 1, "tap reporter should fail the fixture")
    tap = tap_run.stdout
    require(tap.startswith("TAP version 13\n"), "tap output should start with TAP version 13")
    require("ok " in tap and "export.pass" in tap, "tap missing passing case")
    require("not ok " in tap and "export.fail" in tap, "tap missing failing case")
    require("# SKIP" in tap and "export.skip" in tap, "tap missing skipped case")
    require(tap.strip().splitlines()[-1].startswith("1.."), "tap missing plan")

    xml_run = run(exe, ["--reporters=xml", "--no-color"], work)
    require(xml_run.returncode == 1, "xml reporter should fail the fixture")
    xml_root = ET.fromstring(xml_run.stdout)
    require(xml_root.tag == "ZeroErr", "xml reporter should keep the ZeroErr root")
    xml_status = [
        node.get("status")
        for result in xml_root.findall(".//Result")
        for node in [result]
    ]
    require("skipped" in xml_status, "xml reporter should export skipped cases")
    require("failed" in xml_status, "xml reporter should export failed cases")

    print("reporter export checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
