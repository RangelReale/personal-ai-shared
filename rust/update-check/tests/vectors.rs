//! Runs the shared vectors in spec/update-check/vectors.

use std::cmp::Ordering;
use std::path::PathBuf;
use std::time::{Duration, SystemTime};

use serde_json::Value;
use update_check::{
    Platform, State, Trigger, compare_versions, evaluate, find_asset, is_due, parse_manifest,
};

fn cases(file: &str) -> Vec<Value> {
    let path: PathBuf = [
        env!("CARGO_MANIFEST_DIR"),
        "..",
        "..",
        "spec",
        "update-check",
        "vectors",
        file,
    ]
    .iter()
    .collect();
    let text = std::fs::read_to_string(&path).unwrap_or_else(|e| panic!("{path:?}: {e}"));
    let root: Value = serde_json::from_str(&text).unwrap();
    let cases = root["cases"].as_array().unwrap().clone();
    assert!(!cases.is_empty(), "{file} has no cases");
    cases
}

fn name(case: &Value) -> &str {
    case["name"].as_str().unwrap()
}

fn opt_str(v: &Value) -> Option<String> {
    v.as_str().map(str::to_owned)
}

/// `YYYY-MM-DDTHH:MM:SSZ` to a time.
fn time(s: &str) -> SystemTime {
    let n = |r: std::ops::Range<usize>| s[r].parse::<i64>().unwrap();
    let (y, m, d) = (n(0..4), n(5..7), n(8..10));
    // Days from 1970-01-01 (Howard Hinnant's days_from_civil).
    let y = if m <= 2 { y - 1 } else { y };
    let era = y.div_euclid(400);
    let yoe = y - era * 400;
    let doy = (153 * (if m > 2 { m - 3 } else { m + 9 }) + 2) / 5 + d - 1;
    let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    let days = era * 146_097 + doe - 719_468;
    let secs = days * 86_400 + n(11..13) * 3600 + n(14..16) * 60 + n(17..19);
    SystemTime::UNIX_EPOCH + Duration::from_secs(u64::try_from(secs).unwrap())
}

fn state(v: &Value) -> State {
    State {
        enabled: v["enabled"].as_bool().unwrap(),
        last_check: v["last_check"].as_str().map(time),
        skipped_version: opt_str(&v["skipped_version"]),
    }
}

fn trigger(v: &Value) -> Trigger {
    match v.as_str().unwrap() {
        "auto" => Trigger::Automatic,
        "manual" => Trigger::Manual,
        other => panic!("trigger {other}"),
    }
}

fn platform(case: &Value) -> Platform {
    Platform {
        os: opt_str(&case["os"]).unwrap(),
        arch: opt_str(&case["arch"]).unwrap(),
    }
}

/// A manifest for the cases that give only its assets.
fn manifest_with(assets: &Value) -> update_check::Manifest {
    let raw = serde_json::json!({ "schema": 1, "version": "1.0.0", "url": "https://e.com/r", "assets": assets });
    parse_manifest(raw.to_string().as_bytes()).unwrap()
}

#[test]
fn compare() {
    for case in cases("compare.json") {
        let expected = case["expected"].as_i64().map(|e| match e {
            -1 => Ordering::Less,
            0 => Ordering::Equal,
            _ => Ordering::Greater,
        });
        let got = compare_versions(case["a"].as_str().unwrap(), case["b"].as_str().unwrap());
        assert_eq!(got, expected, "{}", name(&case));
    }
}

#[test]
fn manifest() {
    for case in cases("manifest.json") {
        let got = parse_manifest(case["raw"].as_str().unwrap().as_bytes());
        if !case["valid"].as_bool().unwrap() {
            assert!(got.is_err(), "{} should be refused", name(&case));
            continue;
        }
        let m = got.unwrap_or_else(|e| panic!("{}: {e}", name(&case)));
        assert_eq!(
            m.version,
            case["version"].as_str().unwrap(),
            "{}",
            name(&case)
        );
        assert_eq!(m.url, case["url"].as_str().unwrap(), "{}", name(&case));
        assert_eq!(m.notes, case["notes"].as_str().unwrap(), "{}", name(&case));
        let keys: Vec<&str> = m.assets.keys().map(String::as_str).collect();
        let expected: Vec<&str> = case["asset_keys"]
            .as_array()
            .unwrap()
            .iter()
            .map(|k| k.as_str().unwrap())
            .collect();
        assert_eq!(keys, expected, "{}", name(&case));
    }
}

#[test]
fn asset() {
    for case in cases("asset.json") {
        let m = manifest_with(&case["assets"]);
        let got = find_asset(&m, &platform(&case)).map(|a| a.key.clone());
        assert_eq!(got, opt_str(&case["expected"]), "{}", name(&case));
    }
}

#[test]
fn due() {
    for case in cases("due.json") {
        let got = is_due(
            &state(&case["state"]),
            time(case["now"].as_str().unwrap()),
            trigger(&case["trigger"]),
        );
        assert_eq!(got, case["expected"].as_bool().unwrap(), "{}", name(&case));
    }
}

#[test]
fn evaluate_cases() {
    for case in cases("evaluate.json") {
        let m = parse_manifest(case["manifest"].to_string().as_bytes())
            .unwrap_or_else(|e| panic!("{}: {e}", name(&case)));
        let got = evaluate(
            &m,
            case["current"].as_str().unwrap(),
            &state(&case["state"]),
            trigger(&case["trigger"]),
            &platform(&case),
        );
        let expected = &case["expected"];
        match got {
            None => assert!(expected.is_null(), "{}: expected an update", name(&case)),
            Some(u) => {
                assert!(
                    !expected.is_null(),
                    "{}: expected no update, got {}",
                    name(&case),
                    u.version
                );
                assert_eq!(
                    u.version,
                    expected["version"].as_str().unwrap(),
                    "{}",
                    name(&case)
                );
                assert_eq!(u.url, expected["url"].as_str().unwrap(), "{}", name(&case));
                assert_eq!(
                    u.asset.map(|a| a.key),
                    opt_str(&expected["asset_key"]),
                    "{}",
                    name(&case)
                );
            }
        }
    }
}

#[test]
fn time_parses() {
    assert_eq!(
        time("1970-01-02T00:00:01Z"),
        SystemTime::UNIX_EPOCH + Duration::from_secs(86_401)
    );
    assert_eq!(
        time("2026-11-28T12:00:00Z")
            .duration_since(time("2026-11-27T12:00:00Z"))
            .unwrap(),
        Duration::from_secs(86_400)
    );
}
