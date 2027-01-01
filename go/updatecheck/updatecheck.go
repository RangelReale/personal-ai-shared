// Package updatecheck tells an app when a newer release is out, from the
// update.json manifest that personal-ai-rules releases attach.
//
// It only notifies: it never downloads or installs anything, stores nothing
// and has no UI. The app shows its own notice and keeps the State. The
// contract, shared with the other languages, is spec/update-check/README.md.
package updatecheck

import (
	"encoding/json"
	"errors"
	"fmt"
	"net/url"
	"runtime"
	"strings"
	"time"
	"unicode"
)

// Throttle is how often an automatic check may fetch.
const Throttle = 24 * time.Hour

// State is what the app keeps between runs. Start from DefaultState: the zero
// value has automatic checks off.
type State struct {
	// Enabled turns automatic checks on. A manual check ignores it.
	Enabled bool `json:"enabled"`
	// LastCheck is when a manifest was last read, or zero for never.
	LastCheck time.Time `json:"last_check,omitzero"`
	// SkippedVersion is a version the user chose to skip, or empty.
	SkippedVersion string `json:"skipped_version,omitempty"`
}

// DefaultState is the state of an app that has never checked: automatic checks
// are on.
func DefaultState() State { return State{Enabled: true} }

// Trigger is why a check runs.
type Trigger int

const (
	// Automatic is a check at start-up or on a timer. It fetches at most once
	// in 24 hours, and honors Enabled and SkippedVersion.
	Automatic Trigger = iota
	// Manual is a check the user asked for. It always runs, and ignores
	// Enabled and SkippedVersion.
	Manual
)

// Platform is a system in the manifest's vocabulary.
type Platform struct {
	// OS is "windows", "macos", "linux", "android" or "ios".
	OS string
	// Arch is "x86_64", "aarch64", "x86" or "universal".
	Arch string
}

// CurrentPlatform is the platform this build targets.
func CurrentPlatform() Platform { return platformOf(runtime.GOOS, runtime.GOARCH) }

func platformOf(goos, goarch string) Platform {
	p := Platform{OS: goos, Arch: goarch}
	if goos == "darwin" {
		p.OS = "macos"
	}
	switch goarch {
	case "amd64":
		p.Arch = "x86_64"
	case "arm64":
		p.Arch = "aarch64"
	case "386":
		p.Arch = "x86"
	}
	return p
}

// Asset is one download of a release.
type Asset struct {
	// Key is the manifest's key for it, such as "windows-x86_64".
	Key string `json:"key"`
	// Name is the file name; it may be empty.
	Name string `json:"name,omitempty"`
	// URL is always an absolute http or https URL.
	URL string `json:"url"`
	// Size is in bytes, or 0 when the manifest does not say.
	Size int64 `json:"size,omitempty"`
	// SHA256 is lower-case hex; it may be empty.
	SHA256 string `json:"sha256,omitempty"`
}

// Manifest is what a release says about itself (update.json, schema 1).
type Manifest struct {
	Version string
	// Tag may be empty.
	Tag string
	// Published is ISO 8601 UTC as written, or empty.
	Published string
	// Notes is Markdown; it may be empty.
	Notes string
	// URL is the release page.
	URL string
	// Assets holds the downloads by platform key.
	Assets map[string]Asset
}

// Update is a newer version to tell the user about.
type Update struct {
	Version string `json:"version"`
	// Notes is Markdown from the network; it may be empty.
	Notes string `json:"notes,omitempty"`
	// Published is ISO 8601 UTC as written, or empty.
	Published string `json:"published,omitempty"`
	// URL is the release page.
	URL string `json:"url"`
	// Asset is the download for this platform, or nil when the release has
	// none. Link URL then.
	Asset *Asset `json:"asset,omitempty"`
}

// ErrManifest is wrapped by the errors of ParseManifest.
var ErrManifest = errors.New("bad update manifest")

// ParseManifest reads update.json. It fails when raw is not a schema 1
// manifest.
func ParseManifest(raw []byte) (*Manifest, error) {
	bad := func(format string, args ...any) error {
		return fmt.Errorf("%w: %s", ErrManifest, fmt.Sprintf(format, args...))
	}
	// Decoded field by field: a field of the wrong type is as good as missing.
	var root map[string]json.RawMessage
	if err := json.Unmarshal(raw, &root); err != nil {
		return nil, bad("not a JSON object: %v", err)
	}
	if root == nil {
		return nil, bad("not a JSON object")
	}
	if schema, ok := field[int64](root, "schema"); !ok || schema != 1 {
		return nil, bad("unsupported schema")
	}
	version, _ := field[string](root, "version")
	if !IsValidVersion(version) {
		return nil, bad("missing or invalid version")
	}
	page, _ := field[string](root, "url")
	if !isHTTPURL(page) {
		return nil, bad("missing or invalid url")
	}
	m := &Manifest{Version: version, URL: page, Assets: map[string]Asset{}}
	m.Tag, _ = field[string](root, "tag")
	m.Published, _ = field[string](root, "published")
	m.Notes, _ = field[string](root, "notes")

	assets, _ := field[map[string]json.RawMessage](root, "assets")
	for key := range assets {
		entry, _ := field[map[string]json.RawMessage](assets, key)
		link, _ := field[string](entry, "url")
		if !isHTTPURL(link) {
			continue
		}
		a := Asset{Key: key, URL: link}
		a.Name, _ = field[string](entry, "name")
		if size, _ := field[int64](entry, "size"); size > 0 {
			a.Size = size
		}
		sum, _ := field[string](entry, "sha256")
		a.SHA256 = strings.ToLower(sum)
		m.Assets[key] = a
	}
	return m, nil
}

// field decodes one field. ok is false when it is missing, null or of another
// type.
func field[T any](object map[string]json.RawMessage, key string) (value T, ok bool) {
	raw, found := object[key]
	if !found || string(raw) == "null" {
		return value, false
	}
	if err := json.Unmarshal(raw, &value); err != nil {
		var zero T
		return zero, false
	}
	return value, true
}

// isHTTPURL reports whether s is an absolute http or https URL with a host.
func isHTTPURL(s string) bool {
	if strings.ContainsFunc(s, func(r rune) bool { return unicode.IsSpace(r) || unicode.IsControl(r) }) {
		return false
	}
	u, err := url.Parse(s)
	return err == nil && (u.Scheme == "http" || u.Scheme == "https") && u.Hostname() != ""
}

// FindAsset returns the download for a platform, or nil: "<os>-<arch>", then
// "macos-universal" on macOS, then "<os>".
func FindAsset(m *Manifest, p Platform) *Asset {
	keys := []string{p.OS + "-" + p.Arch}
	if p.OS == "macos" {
		keys = append(keys, "macos-universal")
	}
	for _, key := range append(keys, p.OS) {
		if a, ok := m.Assets[key]; ok {
			return &a
		}
	}
	return nil
}

// IsDue reports whether a check should fetch at all.
func IsDue(s State, now time.Time, t Trigger) bool {
	if t == Manual {
		return true
	}
	if !s.Enabled {
		return false
	}
	// A last check later than now means that the clock moved back.
	return s.LastCheck.IsZero() || s.LastCheck.After(now) || now.Sub(s.LastCheck) >= Throttle
}

// Evaluate returns the update to show for a manifest, or nil: the version is
// not newer, the user skipped it, or the current version is invalid.
func Evaluate(m *Manifest, currentVersion string, s State, t Trigger, p Platform) *Update {
	if order, ok := CompareVersions(m.Version, currentVersion); !ok || order <= 0 {
		return nil
	}
	if t == Automatic && s.SkippedVersion != "" {
		if order, ok := CompareVersions(m.Version, s.SkippedVersion); ok && order <= 0 {
			return nil
		}
	}
	return &Update{Version: m.Version, Notes: m.Notes, Published: m.Published, URL: m.URL, Asset: FindAsset(m, p)}
}

// ManifestURL is the manifest of a GitHub repository's latest release:
// https://github.com/<owner>/<repo>/releases/latest/download/update.json
func ManifestURL(owner, repo string) string {
	return "https://github.com/" + owner + "/" + repo + "/releases/latest/download/update.json"
}
