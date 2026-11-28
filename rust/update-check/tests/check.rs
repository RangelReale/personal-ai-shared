//! check() against a local HTTP server and a file.
#![cfg(feature = "http")]

use std::io::{BufRead, BufReader, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::{Arc, Mutex};
use std::time::{Duration, SystemTime};

use update_check::{Error, Options, Outcome, Platform, State, Trigger, check, check_at};

const MANIFEST: &str = r#"{"schema":1,"version":"1.3.0","url":"https://e.com/r/v1.3.0","notes":"New.","assets":{"windows-x86_64":{"name":"app.exe","url":"https://e.com/app.exe","size":10,"sha256":"ABCD"}}}"#;

/// Serves /update.json, /redirect (to it), /big, /slow, /bad and 404 for anything else; keeps
/// the User-Agent of the last request.
struct FakeServer {
    base: String,
    user_agent: Arc<Mutex<String>>,
}

impl FakeServer {
    fn start() -> Self {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let base = format!("http://{}", listener.local_addr().unwrap());
        let user_agent = Arc::new(Mutex::new(String::new()));
        let ua = Arc::clone(&user_agent);
        std::thread::spawn(move || {
            for stream in listener.incoming().flatten() {
                let ua = Arc::clone(&ua);
                std::thread::spawn(move || serve(stream, &ua));
            }
        });
        Self { base, user_agent }
    }

    fn url(&self, path: &str) -> String {
        format!("{}{path}", self.base)
    }
}

fn serve(mut stream: TcpStream, user_agent: &Mutex<String>) {
    let mut reader = BufReader::new(stream.try_clone().unwrap());
    let mut first = String::new();
    reader.read_line(&mut first).unwrap();
    loop {
        let mut line = String::new();
        if reader.read_line(&mut line).unwrap() == 0 || line == "\r\n" {
            break;
        }
        if let Some((k, v)) = line.split_once(':')
            && k.eq_ignore_ascii_case("user-agent")
        {
            *user_agent.lock().unwrap() = v.trim().to_owned();
        }
    }
    let path = first.split_whitespace().nth(1).unwrap_or("/").to_owned();
    let respond = |stream: &mut TcpStream, status: &str, extra: &str, body: &[u8]| {
        let head = format!(
            "HTTP/1.1 {status}\r\nContent-Length: {}\r\nConnection: close\r\n{extra}\r\n",
            body.len()
        );
        let _ = stream.write_all(head.as_bytes());
        let _ = stream.write_all(body);
    };
    match path.as_str() {
        "/update.json" => respond(
            &mut stream,
            "200 OK",
            "Content-Type: application/json\r\n",
            MANIFEST.as_bytes(),
        ),
        "/redirect" => respond(&mut stream, "302 Found", "Location: /update.json\r\n", b""),
        "/big" => respond(&mut stream, "200 OK", "", &vec![b' '; 2 * 1024 * 1024]),
        "/bad" => respond(&mut stream, "200 OK", "", b"<html>Not Found</html>"),
        "/slow" => {
            std::thread::sleep(Duration::from_secs(3));
            respond(&mut stream, "200 OK", "", MANIFEST.as_bytes());
        }
        _ => respond(&mut stream, "404 Not Found", "", b"missing"),
    }
}

fn options(url: String) -> Options {
    let mut o = Options::new("app", "1.2.0", url);
    o.platform = Some(Platform {
        os: "windows".into(),
        arch: "x86_64".into(),
    });
    o.timeout = Duration::from_secs(1);
    o
}

fn now() -> SystemTime {
    SystemTime::UNIX_EPOCH + Duration::from_secs(1_800_000_000)
}

#[test]
fn finds_an_update_and_sets_last_check() {
    let server = FakeServer::start();
    let r = check_at(
        &options(server.url("/update.json")),
        &State::default(),
        Trigger::Automatic,
        now(),
    );
    let Outcome::UpdateAvailable(u) = r.outcome else {
        panic!("{:?}", r.outcome)
    };
    assert_eq!(u.version, "1.3.0");
    assert_eq!(u.notes, "New.");
    let asset = u.asset.unwrap();
    assert_eq!(
        (asset.key.as_str(), asset.size, asset.sha256.as_str()),
        ("windows-x86_64", Some(10), "abcd")
    );
    assert_eq!(r.state.last_check, Some(now()));
    assert_eq!(*server.user_agent.lock().unwrap(), "app/1.2.0");
}

#[test]
fn follows_a_redirect() {
    let server = FakeServer::start();
    let r = check(
        &options(server.url("/redirect")),
        &State::default(),
        Trigger::Manual,
    );
    assert!(
        matches!(r.outcome, Outcome::UpdateAvailable(_)),
        "{:?}",
        r.outcome
    );
}

#[test]
fn up_to_date_still_sets_last_check() {
    let server = FakeServer::start();
    let mut o = options(server.url("/update.json"));
    o.current_version = "1.3.0".into();
    let r = check_at(&o, &State::default(), Trigger::Automatic, now());
    assert_eq!(r.outcome, Outcome::UpToDate);
    assert_eq!(r.state.last_check, Some(now()));
}

#[test]
fn skipped_version_is_up_to_date_unless_manual() {
    let server = FakeServer::start();
    let o = options(server.url("/update.json"));
    let state = State {
        skipped_version: Some("1.3.0".into()),
        ..State::default()
    };
    assert_eq!(
        check(&o, &state, Trigger::Automatic).outcome,
        Outcome::UpToDate
    );
    assert!(matches!(
        check(&o, &state, Trigger::Manual).outcome,
        Outcome::UpdateAvailable(_)
    ));
}

#[test]
fn not_due_fetches_nothing() {
    let o = options("http://127.0.0.1:1/never".into());
    let state = State {
        last_check: Some(now() - Duration::from_secs(60)),
        ..State::default()
    };
    let r = check_at(&o, &state, Trigger::Automatic, now());
    assert_eq!(r.outcome, Outcome::NotDue);
    assert_eq!(r.state, state);
    let off = State {
        enabled: false,
        ..State::default()
    };
    assert_eq!(
        check_at(&o, &off, Trigger::Automatic, now()).outcome,
        Outcome::NotDue
    );
}

#[test]
fn failures_keep_the_state() {
    let server = FakeServer::start();
    for (path, manifest_error) in [
        ("/missing", false),
        ("/big", false),
        ("/slow", false),
        ("/bad", true),
    ] {
        let r = check_at(
            &options(server.url(path)),
            &State::default(),
            Trigger::Automatic,
            now(),
        );
        match &r.outcome {
            Outcome::Failed(Error::Manifest(_)) => assert!(manifest_error, "{path}"),
            Outcome::Failed(Error::Fetch(_)) => assert!(!manifest_error, "{path}"),
            other => panic!("{path}: {other:?}"),
        }
        assert_eq!(r.state, State::default(), "{path}");
    }
}

#[test]
fn offline_fails() {
    let r = check(
        &options("http://127.0.0.1:1/update.json".into()),
        &State::default(),
        Trigger::Manual,
    );
    assert!(
        matches!(r.outcome, Outcome::Failed(Error::Fetch(_))),
        "{:?}",
        r.outcome
    );
}

#[test]
fn reads_a_file_url() {
    let dir = std::env::temp_dir().join(format!("update-check-test-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let path = dir.join("update.json");
    std::fs::write(&path, MANIFEST).unwrap();
    let url = format!(
        "file:///{}",
        path.display()
            .to_string()
            .replace('\\', "/")
            .trim_start_matches('/')
    );
    let r = check(&options(url), &State::default(), Trigger::Manual);
    std::fs::remove_dir_all(&dir).unwrap();
    assert!(
        matches!(r.outcome, Outcome::UpdateAvailable(_)),
        "{:?}",
        r.outcome
    );
}
