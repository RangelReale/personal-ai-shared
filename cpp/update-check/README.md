# update-check (C++/Qt)

`shared::update_check`: tells the app's users when a newer release is out, from the `update.json`
that personal-ai-rules releases attach (`update-manifest: true` in the release workflow). Qt 6.10+
Core and Network, C++20. The behaviour is the contract in
[spec/update-check/README.md](../../spec/update-check/README.md).

```cmake
set(PAS_BUILD_UPDATE_CHECK ON)
FetchContent_Declare(personal_ai_shared
    GIT_REPOSITORY https://github.com/RangelReale/personal-ai-shared.git
    GIT_TAG v0.1.0
    SOURCE_SUBDIR cpp)
FetchContent_MakeAvailable(personal_ai_shared)
target_link_libraries(myapp PRIVATE shared::update_check)
```

```cpp
#include <shared/update_check.h>
namespace uc = shared::update_check;

// The app keeps the state; the module never stores anything.
uc::State loadState(QSettings& s) {
    return {s.value("updates/enabled", true).toBool(),
            s.value("updates/lastCheck").toDateTime(),
            s.value("updates/skippedVersion").toString()};
}

auto* checker = new uc::Checker({.appName = "favdir",
                                 .currentVersion = QCoreApplication::applicationVersion(),
                                 .manifestUrl = uc::manifestUrl(u"RangelReale", u"favdir")},
                                this);
connect(checker, &uc::Checker::finished, this, [this](const uc::Result& r) {
    QSettings s;
    s.setValue("updates/lastCheck", r.state.lastCheck);
    if (r.outcome == uc::Result::Outcome::UpdateAvailable) {
        // The app's own notice: r.update->version, notes (Markdown), and a link to
        // r.update->asset->url when there is an asset for this platform, else r.update->url.
        // "Skip this version": s.setValue("updates/skippedVersion", r.update->version).
    }
    // A manual check may also say "you are up to date" for UpToDate. Failed: say nothing.
});
QSettings s;
checker->check(loadState(s));                        // at start-up: at most once in 24 h
// checker->check(loadState(s), uc::Trigger::Manual); // from a "Check for updates" menu item
```

### What changed (opt-in)

`r.update->releases` holds what changed, newest first. By default that is the new version alone, from
the manifest's notes. Set `changelogUrl` to get every version since the running one, from the
repository's `CHANGELOG.md` in the [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) format:

```cpp
.changelogUrl = uc::changelogUrl(u"RangelReale", u"favdir")
```

It is fetched only when there is an update, needs no token for a public repository, and never makes a
check fail. For a window with the whole history, fetch the changelog by itself:

```cpp
auto* changelog = new uc::Changelog({.appName = "favdir",
                                     .currentVersion = QCoreApplication::applicationVersion(),
                                     .url = uc::changelogUrl(u"RangelReale", u"favdir")},
                                    this);
connect(changelog, &uc::Changelog::finished, this,
        [](const QList<uc::Release>& releases, const QString& error) {
            // Without releases, error says why: show it, as the user asked for the window.
        });
changelog->fetch();
```

The notes are Markdown from the network: show them with `QTextDocument::MarkdownNoHTML`, and load no
images.

### Behavior

- `check()` never blocks; `finished()` comes once per check, from the event loop.
- Failures (offline, HTTP errors, a bad manifest) come back as `Outcome::Failed` with `error`
  set and are logged to the `shared.update_check` category; never show them.
- A manual check ignores `enabled`, the 24 h throttle and `skippedVersion`.
- For tests, point `manifestUrl` at a `file://` path or a local server, and set `clock` and
  `platform` in the options.
