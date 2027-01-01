package updatecheck

import (
	"context"
	"encoding/json"
	"errors"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

const manifest = `{"schema":1,"version":"1.3.0","url":"https://e.com/r",
	"assets":{"linux-x86_64":{"url":"https://e.com/l","sha256":"AB","size":5}}}`

var now = time.Date(2026, 11, 28, 12, 0, 0, 0, time.UTC)

func options(url string) Options {
	return Options{AppName: "myapp", CurrentVersion: "1.2.0", ManifestURL: url,
		Platform: Platform{"linux", "x86_64"}, Now: func() time.Time { return now }}
}

func serve(t *testing.T, h http.HandlerFunc) string {
	t.Helper()
	srv := httptest.NewServer(h)
	t.Cleanup(srv.Close)
	return srv.URL
}

func TestCheckFollowsARedirectAndReportsTheUpdate(t *testing.T) {
	var agent string
	url := serve(t, func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path != "/cdn" {
			http.Redirect(w, r, "/cdn", http.StatusFound)
			return
		}
		agent = r.UserAgent()
		_, _ = w.Write([]byte(manifest))
	})
	got := Check(context.Background(), options(url), DefaultState(), Automatic)
	if got.Outcome != UpdateAvailable || got.Update == nil {
		t.Fatalf("got %+v", got)
	}
	if want := (Asset{Key: "linux-x86_64", URL: "https://e.com/l", SHA256: "ab", Size: 5}); *got.Update.Asset != want {
		t.Errorf("asset %+v, want %+v", *got.Update.Asset, want)
	}
	if !got.State.LastCheck.Equal(now) {
		t.Errorf("last check %v, want %v", got.State.LastCheck, now)
	}
	if agent != "myapp/1.2.0" {
		t.Errorf("User-Agent %q", agent)
	}
}

func TestCheckUpToDateKeepsTheTime(t *testing.T) {
	o := options(serve(t, func(w http.ResponseWriter, _ *http.Request) { _, _ = w.Write([]byte(manifest)) }))
	o.CurrentVersion = "1.3.0"
	got := Check(context.Background(), o, DefaultState(), Automatic)
	if got.Outcome != UpToDate || !got.State.LastCheck.Equal(now) {
		t.Errorf("got %+v", got)
	}
}

func TestCheckNotDueFetchesNothing(t *testing.T) {
	url := serve(t, func(http.ResponseWriter, *http.Request) { t.Error("fetched") })
	s := State{Enabled: true, LastCheck: now.Add(-time.Hour)}
	if got := Check(context.Background(), options(url), s, Automatic); got.Outcome != NotDue || got.State != s {
		t.Errorf("got %+v", got)
	}
}

func TestCheckFailuresLeaveTheState(t *testing.T) {
	large := strings.Repeat(" ", DefaultMaxSize) + manifest
	for name, h := range map[string]http.HandlerFunc{
		"status":    func(w http.ResponseWriter, _ *http.Request) { w.WriteHeader(http.StatusNotFound) },
		"not JSON":  func(w http.ResponseWriter, _ *http.Request) { _, _ = w.Write([]byte("<html>")) },
		"too large": func(w http.ResponseWriter, _ *http.Request) { _, _ = w.Write([]byte(large)) },
		"timeout":   func(_ http.ResponseWriter, r *http.Request) { <-r.Context().Done() },
	} {
		t.Run(name, func(t *testing.T) {
			o := options(serve(t, h))
			if name == "timeout" {
				o.Timeout = 50 * time.Millisecond
			}
			got := Check(context.Background(), o, DefaultState(), Manual)
			if got.Outcome != Failed || got.Err == nil || got.State != DefaultState() {
				t.Errorf("got %+v", got)
			}
			if name == "not JSON" && !errors.Is(got.Err, ErrManifest) {
				t.Errorf("error %v is not ErrManifest", got.Err)
			}
		})
	}
}

func TestCheckReadsAFile(t *testing.T) {
	path := filepath.Join(t.TempDir(), "update.json")
	if err := os.WriteFile(path, []byte(manifest), 0o600); err != nil {
		t.Fatal(err)
	}
	slash := filepath.ToSlash(path)
	if !strings.HasPrefix(slash, "/") {
		slash = "/" + slash
	}
	if got := Check(context.Background(), options("file://"+slash), DefaultState(), Manual); got.Outcome != UpdateAvailable {
		t.Errorf("got %+v", got)
	}
}

func TestStateRoundTrip(t *testing.T) {
	for _, s := range []State{DefaultState(), {LastCheck: now, SkippedVersion: "1.3.0"}} {
		raw, err := json.Marshal(s)
		if err != nil {
			t.Fatal(err)
		}
		var got State
		if err := json.Unmarshal(raw, &got); err != nil || got != s {
			t.Errorf("%s gave %+v (%v), want %+v", raw, got, err, s)
		}
	}
}

func TestPlatformOf(t *testing.T) {
	for in, want := range map[[2]string]Platform{
		{"darwin", "arm64"}:  {"macos", "aarch64"},
		{"windows", "amd64"}: {"windows", "x86_64"},
		{"linux", "386"}:     {"linux", "x86"},
		{"android", "arm64"}: {"android", "aarch64"},
		{"ios", "arm64"}:     {"ios", "aarch64"},
	} {
		if got := platformOf(in[0], in[1]); got != want {
			t.Errorf("platformOf(%v) = %v, want %v", in, got, want)
		}
	}
}
